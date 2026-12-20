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

  char *at(unsigned I) const { return Arr.elemAddr(I); }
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
/// \p ToEnd. A pointer past the end begins no characters: the library's
/// definition handles it.
static bool charRange(InterpState &S, CodePtr OpPC, const Pointer &P,
                      uint64_t N, WriteKind Write, bool ToEnd, CharRange &R) {
  if (!P.isBlockPointer() || P.isZero() || P.isDummy() ||
      P.isConstexprUnknown() || !P.isLive() || !P.isArrayElement() ||
      P.isElementPastEnd() || P.isOnePastEnd())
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
  OptPrimType T =
      AT ? S.getContext().classify(AT->getElementType()) : std::nullopt;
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

/// libstdc++'s __gnu_cxx::char_traits<C> fills and copies by
/// std::construct_at, one character at a time: the characters written may be
/// ones whose lifetime has not begun, as in the storage a std::string has
/// just allocated. std::char_traits<C> assigns, so its characters must be
/// alive; libstdc++'s forwards to __gnu_cxx::char_traits<C> in constant
/// evaluation, and a call the fast path declines reaches that one through
/// its body.
static WriteKind writeKind(const FunctionDecl *FD) {
  const DeclContext *DC = FD->getDeclContext()->getParent();
  while (DC && DC->isInlineNamespace())
    DC = DC->getParent();
  if (const auto *NS = dyn_cast_or_null<NamespaceDecl>(DC);
      NS && NS->getIdentifier() && NS->getName() == "__gnu_cxx")
    return WriteKind::Construct;
  return WriteKind::Assign;
}

namespace {

/// The arguments of the call of a standard library function, on the stack.
struct StdCallArgs {
  InterpState &S;
  CodePtr OpPC;
  const Function *Func;
  unsigned ArgSize;

  StdCallArgs(InterpState &S, CodePtr OpPC, const Function *Func)
      : S(S), OpPC(OpPC), Func(Func), ArgSize(Func->getArgSize()) {}

  PrimType type(unsigned I) const { return Func->getParamDescriptor(I).T; }
  unsigned offset(unsigned I) const {
    return ArgSize - Func->getParamDescriptor(I).Offset;
  }
  const Pointer &ptr(unsigned I) const {
    return S.Stk.peek<Pointer>(offset(I));
  }
  /// Argument \p I as a size: an integer that is a number and not negative.
  bool size(unsigned I, uint64_t &V) const {
    PrimType T = type(I);
    if (!isIntegerType(T) || T == PT_IntAP || T == PT_IntAPS || T == PT_Bool)
      return false;
    bool OK = false;
    FIXED_SIZE_INT_TYPE_SWITCH(T, {
      const T &X = S.Stk.peek<T>(offset(I));
      OK = X.isNumber() && !X.isNegative();
      if (OK)
        V = uint64_t(X);
    });
    return OK;
  }
};

/// What the call returns, once the arguments are popped: a pointer or an
/// integer.
struct StdCallResult {
  bool IsPointer = true;
  Pointer P;
  int64_t I = 0;
};

} // namespace

/// assign(p, n, c): n characters c from p on.
static bool traitsAssign(const StdCallArgs &A, PrimType RetT, WriteKind Writes,
                         StdCallResult &Result) {
  uint64_t N;
  CharRange R;
  if (RetT != PT_Ptr || !A.size(1, N) ||
      !charRange(A.S, A.OpPC, A.ptr(0), N, Writes, false, R) ||
      A.type(2) != R.T)
    return false;
  bool OK = true;
  FIXED_SIZE_INT_TYPE_SWITCH(R.T, {
    const T &C = A.S.Stk.peek<T>(A.offset(2));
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
  Result.P = A.ptr(0);
  return true;
}

/// copy(d, s, n) and move(d, s, n): n characters from s to d.
static bool traitsCopy(const StdCallArgs &A, PrimType RetT, WriteKind Writes,
                       StdCallResult &Result) {
  uint64_t N;
  CharRange D;
  CharSource Src;
  if (RetT != PT_Ptr || !A.size(2, N) ||
      !charSource(A.S, A.OpPC, A.ptr(1), N, false, Src) ||
      !charRange(A.S, A.OpPC, A.ptr(0), N, Writes, false, D) ||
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
  Result.P = A.ptr(0);
  return true;
}

/// The number of characters of the string literal \p P points into before
/// its first zero.
static std::optional<unsigned> literalLength(const StdCallArgs &A,
                                             const Pointer &P) {
  CharSource Src;
  if (!charSource(A.S, A.OpPC, P, 0, /*ToEnd=*/true, Src))
    return std::nullopt;
  std::optional<unsigned> Len;
  FIXED_SIZE_INT_TYPE_SWITCH(Src.type(), {
    for (unsigned I = 0; I != Src.size(); ++I)
      if (Src.get<T>(I).isZero()) {
        Len = I;
        break;
      }
  });
  return Len;
}

/// The number of characters of the array \p P points into before its first
/// zero, the zero included in the characters that must be readable.
static std::optional<unsigned> arrayLength(const StdCallArgs &A,
                                           const Pointer &P) {
  CharRange R;
  if (!charRange(A.S, A.OpPC, P, 0, WriteKind::None, /*ToEnd=*/true, R))
    return std::nullopt;
  std::optional<unsigned> Len;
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
  if (!Len)
    return std::nullopt;
  R.N = *Len + 1;
  if (!readable(R))
    return std::nullopt;
  return Len;
}

/// length(p): the characters up to the first zero, which must be in the
/// array.
static bool traitsLength(const StdCallArgs &A, PrimType RetT,
                         StdCallResult &Result) {
  if (!isIntegerType(RetT))
    return false;
  const Pointer &P = A.ptr(0);
  std::optional<unsigned> Len =
      P.isStringPointer() ? literalLength(A, P) : arrayLength(A, P);
  if (!Len)
    return false;
  Result.IsPointer = false;
  Result.I = *Len;
  return true;
}

/// compare(a, b, n): -1, 0 or 1. char compares as unsigned char
/// (std::char_traits<char>::lt); the other character types by value.
static bool traitsCompare(const StdCallArgs &A, PrimType RetT,
                          StdCallResult &Result) {
  uint64_t N;
  CharSource X, Y;
  if (!isIntegerType(RetT) || !A.size(2, N) ||
      !charSource(A.S, A.OpPC, A.ptr(0), N, false, X) ||
      !charSource(A.S, A.OpPC, A.ptr(1), N, false, Y) || X.type() != Y.type())
    return false;
  bool AsUnsigned = A.Func->getDecl()
                        ->getParamDecl(0)
                        ->getType()
                        ->getPointeeType()
                        .getCanonicalType()
                        .getUnqualifiedType() == A.S.getASTContext().CharTy;
  bool OK = true;
  int Cmp = 0;
  FIXED_SIZE_INT_TYPE_SWITCH(X.type(), {
    for (unsigned I = 0; I != X.size() && OK && !Cmp; ++I) {
      const T CX = X.get<T>(I);
      const T CY = Y.get<T>(I);
      if (!CX.isNumber() || !CY.isNumber()) {
        OK = false;
      } else if (AsUnsigned) {
        uint64_t BX = bits(CX);
        uint64_t BY = bits(CY);
        Cmp = BX < BY ? -1 : BX > BY ? 1 : 0;
      } else {
        auto C = CX.compare(CY);
        Cmp = C == ComparisonCategoryResult::Less      ? -1
              : C == ComparisonCategoryResult::Greater ? 1
                                                       : 0;
      }
    }
  });
  if (!OK)
    return false;
  Result.IsPointer = false;
  Result.I = Cmp;
  return true;
}

/// find(p, n, c): a pointer to the first of the n characters from p on that
/// is c. Not found: the null pointer, which the library's definition
/// returns.
static bool traitsFind(const StdCallArgs &A, PrimType RetT,
                       StdCallResult &Result) {
  uint64_t N;
  CharSource R;
  const Pointer &CP = A.ptr(2);
  if (RetT != PT_Ptr || !A.size(1, N) ||
      !charSource(A.S, A.OpPC, A.ptr(0), N, false, R))
    return false;
  // The character searched for: a reference to one.
  if (!CP.isBlockPointer() || CP.isZero() || CP.isDummy() || !CP.isLive() ||
      !checkAccess(A.S, A.OpPC, CP, WriteKind::None))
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
  if (!OK || !At)
    return false;
  Result.P = A.ptr(0).atIndex(*At);
  return true;
}

/// Whether the parameters of \p Func are pointers (or a reference, find's
/// character) where the operation \p Kind has them.
static bool hasShape(const StdCallArgs &A, Function::StdCall Kind) {
  using K = Function::StdCall;
  const char *Shape = Kind == K::TraitsAssign   ? "pii"
                      : Kind == K::TraitsLength ? "p"
                      : Kind == K::TraitsFind   ? "pip"
                                                : "ppi";
  unsigned NumParams = A.Func->getNumWrittenParams();
  if (NumParams != std::strlen(Shape))
    return false;
  for (unsigned I = 0; I != NumParams; ++I)
    if ((A.type(I) == PT_Ptr) != (Shape[I] == 'p'))
      return false;
  return true;
}

/// Runs the operation \p Kind on the arguments \p A.
static bool runStdCall(const StdCallArgs &A, Function::StdCall Kind,
                       PrimType RetT, WriteKind Writes, StdCallResult &Result) {
  using K = Function::StdCall;
  switch (Kind) {
  case K::None:
    return false;
  case K::TraitsAssign:
    return traitsAssign(A, RetT, Writes, Result);
  case K::TraitsCopy:
  case K::TraitsMove:
    return traitsCopy(A, RetT, Writes, Result);
  case K::TraitsLength:
    return traitsLength(A, RetT, Result);
  case K::TraitsCompare:
    return traitsCompare(A, RetT, Result);
  case K::TraitsFind:
    return traitsFind(A, RetT, Result);
  }
  llvm_unreachable("unknown standard library call");
}

bool clang::interp::callStdFunction(InterpState &S, CodePtr OpPC,
                                    const Function *Func) {
  if (!S.inConstantContext() || S.checkingPotentialConstantExpression() ||
      Func->hasThisPointer() || Func->hasRVO())
    return false;
  const FunctionDecl *FD = Func->getDecl();
  if (!FD)
    return false;
  OptPrimType RetT = S.getContext().classify(FD->getReturnType());
  if (!RetT)
    return false;
  StdCallArgs A(S, OpPC, Func);
  Function::StdCall Kind = Func->getStdCall();
  StdCallResult Result;
  if (!hasShape(A, Kind) || !runStdCall(A, Kind, *RetT, writeKind(FD), Result))
    return false;

  // The arguments, last first, then the result.
  for (unsigned I = Func->getNumWrittenParams(); I-- != 0;)
    TYPE_SWITCH(A.type(I), S.Stk.discard<T>());
  if (Result.IsPointer) {
    S.Stk.push<Pointer>(Result.P);
  } else {
    FIXED_SIZE_INT_TYPE_SWITCH(*RetT, { S.Stk.push<T>(T::from(Result.I)); });
  }
  return true;
}
