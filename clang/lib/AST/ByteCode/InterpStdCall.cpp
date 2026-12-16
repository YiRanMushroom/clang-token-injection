//===--- InterpStdCall.cpp - Standard library functions, run in place ----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// In constant evaluation the standard library's strings fill, copy and
// measure characters one at a time (std::char_traits<C>::assign with a
// std::construct_at per character, so that each one's lifetime begins): a
// 2 MB std::string took about 48 million interpreted steps. The interpreter
// does these operations itself on a range of characters of one array, with
// the same effects: the characters written are initialized and alive, the
// ones read must be. When anything is not as simple (a pointer that is not
// into an array of the character type, an uninitialized or dead character,
// a range past the array, an object the evaluation may not modify), it does
// nothing and the library's definition runs, which says what is wrong.
//
//===----------------------------------------------------------------------===//

#include "Function.h"
#include "InitMap.h"
#include "Interp.h"
#include "InterpStack.h"
#include "InterpState.h"
#include "Pointer.h"
#include "PrimType.h"
#include <cstring>

using namespace clang;
using namespace clang::interp;

namespace {

/// The characters [First, First + N) of the array of primitive values Arr.
struct CharRange {
  PtrView Arr;
  unsigned First = 0;
  unsigned N = 0;
  PrimType T = PT_Sint8;

  char *at(unsigned I) const {
    const Descriptor *D = Arr.getFieldDesc();
    return reinterpret_cast<char *>(Arr.Pointee->data()) + Arr.Base +
           sizeof(InitMapPtr) + size_t(I) * D->getElemSize();
  }
};

} // namespace

/// How the library writes a character: by assignment, or by constructing it
/// (std::construct_at), which begins its lifetime.
enum class WriteKind { None, Assign, Construct };

/// Checks a pointer and its block the way a load, a store or a
/// construct_at through it does, without a diagnostic.
static bool checkAccess(InterpState &S, CodePtr OpPC, const Pointer &P,
                        WriteKind Write) {
  PushIgnoreDiags(S);
  bool OK = Write != WriteKind::None
                ? CheckStore(S, OpPC, P, AK_Assign,
                             /*WillBeActivated=*/Write == WriteKind::Construct)
                : CheckLoad(S, OpPC, P, AK_Read);
  PopIgnoreDiags(S);
  return OK;
}

/// The array of characters \p P points into, from \p P on; at most to the
/// end of the array (\p N is then the number of elements up to it) when
/// \p ToEnd.
static bool charRange(InterpState &S, CodePtr OpPC, const Pointer &P,
                      uint64_t N, WriteKind Write, bool ToEnd, CharRange &R) {
  if (!P.isBlockPointer() || P.isZero() || P.isDummy() ||
      P.isConstexprUnknown() || !P.isLive() || !P.isArrayElement())
    return false;
  const Descriptor *D = P.getFieldDesc();
  if (!D->isPrimitiveArray() || D->isUnknownSizeArray() ||
      !isIntegerType(D->getPrimType()) || D->getPrimType() == PT_IntAP ||
      D->getPrimType() == PT_IntAPS || D->getPrimType() == PT_Bool)
    return false;
  int64_t I = P.getIndex();
  unsigned NumElems = D->getNumElems();
  if (I < 0 || uint64_t(I) >= NumElems)
    return false;
  if (ToEnd)
    N = NumElems - I;
  if (N == 0 || uint64_t(I) + N > NumElems)
    return false;
  if (!checkAccess(S, OpPC, P, Write))
    return false;
  R.Arr = P.view().getArray();
  R.First = unsigned(I);
  R.N = unsigned(N);
  R.T = D->getPrimType();
  return true;
}

/// Whether the characters of \p R are initialized and alive.
static bool readable(const CharRange &R) {
  // A global array at the start of its block (a string literal) is
  // initialized when the block is (PtrView::isElementInitialized).
  if (R.Arr.Offset == 0 && R.Arr.Pointee->isGlobal())
    return R.Arr.isElementInitialized(R.First);
  InitMapPtr &IM = R.Arr.getInitMap();
  if (IM.allInitialized())
    return true;
  if (!IM.hasInitMap())
    return false;
  for (unsigned I = R.First, E = R.First + R.N; I != E; ++I)
    if (!IM->isElementInitialized(I) || !IM->isElementAlive(I))
      return false;
  return true;
}

/// Characters to read: [First, First + N) of a primitive array (R), or of a
/// string literal that a string pointer points into (Lit; its elements past
/// the code units are zeros).
struct CharSource {
  CharRange R;
  const StringLiteral *Lit = nullptr;

  unsigned first() const { return R.First; }
  unsigned size() const { return R.N; }
  PrimType type() const { return R.T; }
  /// Element \p I of the range (0-based), as \p T.
  template <typename T> T get(unsigned I) const {
    if (!Lit)
      return *reinterpret_cast<const T *>(R.at(R.First + I));
    unsigned Index = R.First + I;
    return T::from(Index < Lit->getLength() ? Lit->getCodeUnit(Index) : 0);
  }
  /// Whether every character is a number (not an address cast to an integer
  /// type); a literal's always are.
  template <typename T> bool numbers() const {
    if (Lit)
      return true;
    for (unsigned I = 0; I != R.N; ++I)
      if (!get<T>(I).isNumber())
        return false;
    return true;
  }
};

/// The characters \p P points to, to be read: as charRange, the characters
/// initialized and alive, or of a string literal.
static bool charSource(InterpState &S, CodePtr OpPC, const Pointer &P,
                       uint64_t N, bool ToEnd, CharSource &Src) {
  if (!P.isStringPointer())
    return charRange(S, OpPC, P, N, WriteKind::None, ToEnd, Src.R) &&
           readable(Src.R);
  const StringLiteral *Lit = P.asStringPointer().getLiteral();
  const auto *AT = S.getASTContext().getAsConstantArrayType(Lit->getType());
  OptPrimType T = AT ? S.getContext().classify(AT->getElementType())
                     : std::nullopt;
  if (!T || !isIntegerType(*T) || *T == PT_IntAP || *T == PT_IntAPS ||
      *T == PT_Bool)
    return false;
  int64_t I = P.getIndex();
  uint64_t Size = AT->getZExtSize();
  if (I < 0 || uint64_t(I) >= Size)
    return false;
  if (ToEnd)
    N = Size - I;
  if (N == 0 || uint64_t(I) + N > Size)
    return false;
  Src.Lit = Lit;
  Src.R.First = unsigned(I);
  Src.R.N = unsigned(N);
  Src.R.T = *T;
  return true;
}

/// Notes the characters of \p R initialized and alive, as std::construct_at
/// on each does.
static void noteWritten(const CharRange &R) {
  InitMapPtr &IM = R.Arr.getInitMap();
  if (IM.allInitialized())
    return;
  const Descriptor *D = R.Arr.getFieldDesc();
  if (!IM.hasInitMap())
    IM.setInitMap(new InitMap(D->getNumElems()));
  for (unsigned I = R.First, E = R.First + R.N; I != E; ++I) {
    IM->startElementLifetime(I);
    if (IM->initializeElement(I)) {
      IM.noteAllInitialized();
      return;
    }
  }
}

template <typename T> static uint64_t bits(const T &V) {
  // The value's bits as the character type's unsigned type.
  return uint64_t(V) &
         (T::bitWidth() == 64 ? ~uint64_t(0)
                              : ((uint64_t(1) << T::bitWidth()) - 1));
}

/// libstdc++'s char_traits (std::char_traits<C> forwards to
/// __gnu_cxx::char_traits<C> in constant evaluation) fill and copy by
/// std::construct_at, one character at a time: the characters written may be
/// ones whose lifetime has not begun, as in the storage a std::string has
/// just allocated. Other libraries write by assignment.
static WriteKind writeKind(const FunctionDecl *FD) {
  const DeclContext *DC = FD->getDeclContext()->getParent();
  while (DC && DC->isInlineNamespace())
    DC = DC->getParent();
  if (const auto *NS = dyn_cast_or_null<NamespaceDecl>(DC);
      NS && NS->getIdentifier() && NS->getName() == "__gnu_cxx")
    return WriteKind::Construct;
  ASTContext &C = FD->getASTContext();
  for (const NamedDecl *D :
       C.getTranslationUnitDecl()->lookup(&C.Idents.get("__gnu_cxx")))
    if (isa<NamespaceDecl>(D))
      return WriteKind::Construct;
  return WriteKind::Assign;
}

bool clang::interp::callStdFunction(InterpState &S, CodePtr OpPC,
                                    const Function *Func) {
  using K = Function::StdCall;
  if (!S.inConstantContext() || S.checkingPotentialConstantExpression() ||
      Func->hasThisPointer() || Func->hasRVO())
    return false;
  const FunctionDecl *FD = Func->getDecl();
  if (!FD)
    return false;
  unsigned ArgSize = Func->getArgSize();
  unsigned NumParams = Func->getNumWrittenParams();
  auto argType = [&](unsigned I) {
    return Func->getParamDescriptor(I).T;
  };
  auto ptrArg = [&](unsigned I) -> const Pointer & {
    return S.Stk.peek<Pointer>(ArgSize - Func->getParamDescriptor(I).Offset);
  };
  auto sizeArg = [&](unsigned I, uint64_t &V) {
    PrimType T = argType(I);
    if (!isIntegerType(T) || T == PT_IntAP || T == PT_IntAPS || T == PT_Bool)
      return false;
    unsigned Off = ArgSize - Func->getParamDescriptor(I).Offset;
    bool OK = false;
    FIXED_SIZE_INT_TYPE_SWITCH(T, {
      const T &X = S.Stk.peek<T>(Off);
      OK = X.isNumber() && !X.isNegative();
      if (OK)
        V = uint64_t(X);
    });
    return OK;
  };
  OptPrimType RetT = S.getContext().classify(FD->getReturnType());
  if (!RetT)
    return false;
  K Kind = Func->getStdCall();
  WriteKind Writes = writeKind(FD);
  // Which parameters are pointers (or a reference, find's character).
  const char *Shape = Kind == K::TraitsAssign   ? "pii"
                      : Kind == K::TraitsLength ? "p"
                      : Kind == K::TraitsFind   ? "pip"
                                                : "ppi";
  if (NumParams != std::strlen(Shape))
    return false;
  for (unsigned I = 0; I != NumParams; ++I)
    if ((argType(I) == PT_Ptr) != (Shape[I] == 'p'))
      return false;

  // The result, once the arguments are popped.
  enum { ResultPtr, ResultInt } ResultKind = ResultPtr;
  Pointer ResultP;
  int64_t ResultI = 0;

  switch (Kind) {
  case K::None:
    return false;
  case K::TraitsAssign: {
    uint64_t N;
    CharRange R;
    if (*RetT != PT_Ptr || !sizeArg(1, N) ||
        !charRange(S, OpPC, ptrArg(0), N, Writes, false, R) ||
        argType(2) != R.T)
      return false;
    unsigned Off = ArgSize - Func->getParamDescriptor(2).Offset;
    bool OK = true;
    FIXED_SIZE_INT_TYPE_SWITCH(R.T, {
      const T &C = S.Stk.peek<T>(Off);
      if (!C.isNumber()) {
        OK = false;
      } else {
        for (unsigned I = R.First, E = R.First + R.N; I != E; ++I)
          *reinterpret_cast<T *>(R.at(I)) = C;
      }
    });
    if (!OK)
      return false;
    noteWritten(R);
    ResultP = ptrArg(0);
    break;
  }
  case K::TraitsCopy:
  case K::TraitsMove: {
    uint64_t N;
    CharRange D;
    CharSource Src;
    if (*RetT != PT_Ptr || !sizeArg(2, N) ||
        !charSource(S, OpPC, ptrArg(1), N, false, Src) ||
        !charRange(S, OpPC, ptrArg(0), N, Writes, false, D) ||
        D.T != Src.type())
      return false;
    bool Numbers = false;
    FIXED_SIZE_INT_TYPE_SWITCH(D.T, { Numbers = Src.numbers<T>(); });
    if (!Numbers)
      return false;
    if (Src.Lit) {
      FIXED_SIZE_INT_TYPE_SWITCH(D.T, {
        for (unsigned I = 0; I != D.N; ++I)
          *reinterpret_cast<T *>(D.at(D.First + I)) = Src.get<T>(I);
      });
    } else {
      // The characters are ElemSize apart in both arrays; they may overlap
      // (move).
      std::memmove(D.at(D.First), Src.R.at(Src.R.First),
                   size_t(N) * D.Arr.getFieldDesc()->getElemSize());
    }
    noteWritten(D);
    ResultP = ptrArg(0);
    break;
  }
  case K::TraitsLength: {
    CharRange R;
    CharSource Src;
    if (!isIntegerType(*RetT))
      return false;
    // Up to the first zero, which must be in the array.
    std::optional<unsigned> Len;
    if (ptrArg(0).isStringPointer()) {
      if (!charSource(S, OpPC, ptrArg(0), 0, /*ToEnd=*/true, Src))
        return false;
      FIXED_SIZE_INT_TYPE_SWITCH(Src.type(), {
        for (unsigned I = 0; I != Src.size(); ++I)
          if (Src.get<T>(I).isZero()) {
            Len = I;
            break;
          }
      });
    } else {
      if (!charRange(S, OpPC, ptrArg(0), 0, WriteKind::None, /*ToEnd=*/true,
                     R))
        return false;
      FIXED_SIZE_INT_TYPE_SWITCH(R.T, {
        for (unsigned I = R.First, E = R.First + R.N; I != E; ++I) {
          const T &C = *reinterpret_cast<const T *>(R.at(I));
          if (!C.isNumber())
            break;
          if (C.isZero()) {
            Len = I - R.First;
            break;
          }
        }
      });
      if (Len) {
        R.N = *Len + 1;
        if (!readable(R))
          return false;
      }
    }
    if (!Len)
      return false;
    ResultKind = ResultInt;
    ResultI = *Len;
    break;
  }
  case K::TraitsCompare: {
    uint64_t N;
    CharSource A, B;
    if (!isIntegerType(*RetT) || !sizeArg(2, N) ||
        !charSource(S, OpPC, ptrArg(0), N, false, A) ||
        !charSource(S, OpPC, ptrArg(1), N, false, B) || A.type() != B.type())
      return false;
    // char compares as unsigned char (std::char_traits<char>::lt); the
    // other character types by value.
    bool AsUnsigned = FD->getParamDecl(0)
                          ->getType()
                          ->getPointeeType()
                          .getCanonicalType()
                          .getUnqualifiedType() == S.getASTContext().CharTy;
    bool OK = true;
    int Result = 0;
    FIXED_SIZE_INT_TYPE_SWITCH(A.type(), {
      for (unsigned I = 0; I != A.size() && OK && !Result; ++I) {
        const T X = A.get<T>(I);
        const T Y = B.get<T>(I);
        if (!X.isNumber() || !Y.isNumber()) {
          OK = false;
        } else if (AsUnsigned) {
          uint64_t BX = bits(X);
          uint64_t BY = bits(Y);
          Result = BX < BY ? -1 : BX > BY ? 1 : 0;
        } else {
          auto C = X.compare(Y);
          Result = C == ComparisonCategoryResult::Less      ? -1
                   : C == ComparisonCategoryResult::Greater ? 1
                                                            : 0;
        }
      }
    });
    if (!OK)
      return false;
    ResultKind = ResultInt;
    ResultI = Result;
    break;
  }
  case K::TraitsFind: {
    uint64_t N;
    CharSource R;
    const Pointer &CP = ptrArg(2);
    if (*RetT != PT_Ptr || !sizeArg(1, N) ||
        !charSource(S, OpPC, ptrArg(0), N, false, R))
      return false;
    // The character searched for: a reference to one.
    if (!CP.isBlockPointer() || CP.isZero() || CP.isDummy() || !CP.isLive() ||
        !checkAccess(S, OpPC, CP, WriteKind::None))
      return false;
    const Descriptor *CD = CP.getFieldDesc();
    bool IsChar = CP.isArrayElement()
                      ? CD->isPrimitiveArray() && CD->getPrimType() == R.type()
                      : CD->isPrimitive() && CD->getPrimType() == R.type();
    if (!IsChar)
      return false;
    std::optional<unsigned> At;
    bool OK = true;
    FIXED_SIZE_INT_TYPE_SWITCH(R.type(), {
      const T &C = CP.deref<T>();
      if (!C.isNumber())
        OK = false;
      for (unsigned I = 0; OK && I != R.size(); ++I) {
        const T X = R.get<T>(I);
        if (!X.isNumber()) {
          OK = false;
        } else if (X.compare(C) == ComparisonCategoryResult::Equal) {
          At = R.first() + I;
          break;
        }
      }
    });
    // Not found: the null pointer, which the library's definition returns.
    if (!OK || !At)
      return false;
    ResultP = ptrArg(0).atIndex(*At);
    break;
  }
  }

  // The arguments, last first, then the result.
  for (unsigned I = NumParams; I-- != 0;)
    TYPE_SWITCH(argType(I), S.Stk.discard<T>());
  if (ResultKind == ResultPtr) {
    S.Stk.push<Pointer>(ResultP);
  } else {
    FIXED_SIZE_INT_TYPE_SWITCH(*RetT, { S.Stk.push<T>(T::from(ResultI)); });
  }
  return true;
}
