//===--- InterpBuiltinRaw.cpp - The std::meta::raw primitives ----------*- C++
//-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The builtins of clang/include/clang/Basic/BuiltinsMetaRaw.td: unchecked
// memory outside the evaluator's object model. An address is a real address of
// this process, 64 bits on every target; nothing is checked, on purpose:
// whoever calls them guarantees their use. A reflection in raw memory is an
// 8-byte handle (RawMemory.h). Memory still allocated when an evaluation
// succeeds makes it fail (checkRawLeaks, from the CheckAllocations opcode); it
// is released with the InterpState either way.
//
//===----------------------------------------------------------------------===//

#include "Interp.h"
#include "InterpBuiltinBitCast.h"
#include "InterpBuiltinMeta.h"
#include "InterpFrame.h"
#include "InterpState.h"
#include "MemberPointer.h"
#include "PrimType.h"
#include "RawMemory.h"
#include "Record.h"
#include "Reflect.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/SourceManager.h"
#include "llvm/ADT/STLExtras.h"
#include <cstdlib>
#include <cstring>

using namespace clang;
using namespace clang::interp;

static uint64_t popInt(InterpState &S, const Expr *E) {
  uint64_t R = 0;
  INT_TYPE_SWITCH(*S.getContext().classify(E->getType()),
                  { R = static_cast<uint64_t>(S.Stk.pop<T>()); });
  return R;
}

static void pushInt(InterpState &S, uint64_t V, QualType QT) {
  INT_TYPE_SWITCH(*S.getContext().classify(QT), { S.Stk.push<T>(T::from(V)); });
}

static void *addr(uint64_t A) { return reinterpret_cast<void *>(uintptr_t(A)); }

/// Copies N characters of the evaluator's array at P (a string literal or a
/// char array) to Out. False if P does not point to N readable characters.
static bool readChars(const Pointer &P, uint64_t N, char *Out) {
  if (N == 0)
    return true;
  if (P.isStringPointer()) {
    const StringLiteral *Lit = P.asStringPointer().getLiteral();
    int64_t B = P.getIndex();
    StringRef Bytes = Lit->getBytes();
    if (Lit->getCharByteWidth() != 1 || B < 0 ||
        uint64_t(B) + N > Bytes.size() + 1)
      return false;
    for (uint64_t I = 0; I != N; ++I) {
      uint64_t Idx = uint64_t(B) + I;
      Out[I] = Idx < Bytes.size() ? Bytes[Idx] : '\0';
    }
    return true;
  }
  if (!P.isBlockPointer() || !P.isLive() || !P.isArrayElement())
    return false;
  PrimType ElemT = P.getFieldDesc()->getPrimType();
  if (ElemT != PT_Sint8 && ElemT != PT_Uint8)
    return false;
  int64_t B = P.getIndex();
  if (B < 0 || uint64_t(B) + N > P.getNumElems())
    return false;
  PtrView V = P.view();
  for (uint64_t I = 0; I != N; ++I) {
    PtrView E = V.atIndex(unsigned(uint64_t(B) + I));
    if (!E.isInitialized())
      return false;
    Out[I] = ElemT == PT_Sint8
                 ? char(int8_t(E.deref<PrimConv<PT_Sint8>::T>()))
                 : char(uint8_t(E.deref<PrimConv<PT_Uint8>::T>()));
  }
  return true;
}

/// Where an allocation is reported if it is never freed: the first call
/// outside the system headers (std::meta::raw, the gtl containers) on the way
/// to raw_alloc, or the evaluated expression.
static SourceLocation allocationSite(InterpState &S, const CallExpr *Call) {
  const SourceManager &SM = S.getASTContext().getSourceManager();
  SourceLocation Loc = Call->getExprLoc();
  for (const InterpFrame *F = S.Current;
       SM.isInSystemHeader(SM.getExpansionLoc(Loc));) {
    if (!F || F->isBottomFrame())
      return S.getEvalLocation().isValid() ? S.getEvalLocation() : Loc;
    const auto *Caller = static_cast<const InterpFrame *>(F->getCaller());
    if (!Caller || Caller->isBottomFrame())
      return S.getEvalLocation().isValid() ? S.getEvalLocation() : Loc;
    Loc = Caller->getLocation(F->getRetPC());
    F = Caller;
  }
  return Loc;
}

void *clang::interp::allocateRaw(InterpState &S, const CallExpr *Call,
                                 uint64_t Bytes) {
  void *P = std::malloc(Bytes ? Bytes : 1);
  if (!P) {
    S.FFDiag(Call->getExprLoc(), diag::note_invalid_subexpr_in_const_expr);
    return nullptr;
  }
  S.getRawMemory().Allocations.try_emplace(P, allocationSite(S, Call));
  return P;
}

namespace {
/// What an object of the evaluator owns at a place in its bytes, so that a
/// bit copy of it must hand it over: a Pointer or MemberPointer (on the list
/// of the block it points to) or a primitive array's InitMapPtr.
struct Owned {
  unsigned Offset;
  enum Kind : uint8_t { Ptr, MemberPtr, InitMap } K;
};
} // namespace

static void collectOwned(const Descriptor *D, unsigned Off,
                         SmallVectorImpl<Owned> &Out) {
  if (D->isPrimitive()) {
    if (D->getPrimType() == PT_Ptr)
      Out.push_back({Off, Owned::Ptr});
    else if (D->getPrimType() == PT_MemberPtr)
      Out.push_back({Off, Owned::MemberPtr});
    return;
  }
  if (D->isPrimitiveArray()) {
    Out.push_back({Off, Owned::InitMap});
    PrimType T = D->getPrimType();
    if (T != PT_Ptr && T != PT_MemberPtr)
      return;
    for (unsigned I = 0, N = D->getNumElems(); I != N; ++I)
      Out.push_back({unsigned(Off + sizeof(InitMapPtr) + I * D->getElemSize()),
                     T == PT_Ptr ? Owned::Ptr : Owned::MemberPtr});
    return;
  }
  if (D->isCompositeArray()) {
    for (unsigned I = 0, N = D->getNumElems(); I != N; ++I)
      collectOwned(D->ElemDesc,
                   Off + I * D->getElemSize() + sizeof(InlineDescriptor), Out);
    return;
  }
  if (D->isRecord()) {
    const Record *R = D->ElemRecord;
    for (const Record::Field &F : R->fields())
      collectOwned(F.Desc, Off + F.Offset, Out);
    for (const Record::Base &B : R->bases())
      collectOwned(B.Desc, Off + B.Offset, Out);
    for (const Record::Base &B : R->virtual_bases())
      collectOwned(B.Desc, Off + B.Offset, Out);
  }
}

/// The element \p P points to (narrowed or not), as a view of its array:
/// only an element of storage from std::allocator or operator new. An object
/// from new or a local ends its life only by delete or its scope, which
/// would destroy it a second time.
static std::optional<PtrView> arrayElement(const Pointer &P) {
  if (!P.isBlockPointer() || !P.isLive() || !P.block()->isDynamic())
    return std::nullopt;
  DynAllocKind K = P.block()->getDescriptor()->getDynAllocKind();
  if (K != DynAllocKind::StdAllocator && K != DynAllocKind::BuiltinOperatorNew)
    return std::nullopt;
  PtrView V = P.view();
  if (V.Base != 0 && V.Base == V.Offset)
    V = V.expand();
  if (!V.inArray() || V.Offset == V.Base || V.isElementPastEnd())
    return std::nullopt;
  return V;
}

namespace {
/// The N elements raw_relocate moves from the array Src to the array Dst.
struct Relocation {
  PtrView Src, Dst;
  uint64_t N;
  /// The size of an element, and of the inline descriptor it starts with
  /// (zero in a primitive array).
  unsigned ES, Head;
  bool Composite;
  /// Where the storage of the first element starts, in Src and Dst.
  uint64_t SrcStart, DstStart;
  /// What each element owns, by offset in it.
  SmallVector<Owned, 8> Per;

  Relocation(PtrView Src, PtrView Dst, uint64_t N) : Src(Src), Dst(Dst), N(N) {
    const Descriptor *AD = Src.getFieldDesc();
    Composite = AD->ElemDesc;
    ES = AD->getElemSize();
    Head = Composite ? sizeof(InlineDescriptor) : 0;
    SrcStart = Src.Offset - Head;
    DstStart = Dst.Offset - Head;
    if (Composite)
      collectOwned(AD->ElemDesc, Head, Per);
    else if (AD->getPrimType() == PT_Ptr)
      Per.push_back({0, Owned::Ptr});
    else if (AD->getPrimType() == PT_MemberPtr)
      Per.push_back({0, Owned::MemberPtr});
  }

  uint64_t bytes() const { return N * ES; }
  std::byte *source(uint64_t I) const {
    return Src.Pointee->data() + SrcStart + I * ES;
  }
  std::byte *target(uint64_t I) const {
    return Dst.Pointee->data() + DstStart + I * ES;
  }
};
} // namespace

/// Moves the bits of the elements, handing over what they own: taken off
/// them before the move, given back after it.
static void moveElements(const Relocation &R) {
  unsigned NumPtrs = 0, NumMemberPtrs = 0;
  for (const Owned &O : R.Per) {
    NumPtrs += O.K == Owned::Ptr;
    NumMemberPtrs += O.K == Owned::MemberPtr;
  }
  SmallVector<Pointer, 0> Ptrs;
  SmallVector<MemberPointer, 0> MemberPtrs;
  Ptrs.reserve(NumPtrs * R.N);
  MemberPtrs.reserve(NumMemberPtrs * R.N);
  for (uint64_t I = 0; I != R.N; ++I)
    for (const Owned &O : R.Per) {
      std::byte *At = R.source(I) + O.Offset;
      if (O.K == Owned::Ptr)
        Ptrs.push_back(std::move(*reinterpret_cast<Pointer *>(At)));
      else if (O.K == Owned::MemberPtr)
        MemberPtrs.push_back(std::move(*reinterpret_cast<MemberPointer *>(At)));
    }
  std::memmove(R.target(0), R.source(0), R.bytes());
  unsigned PI = 0, MI = 0;
  for (uint64_t I = 0; I != R.N; ++I)
    for (const Owned &O : R.Per) {
      std::byte *At = R.target(I) + O.Offset;
      if (O.K == Owned::Ptr)
        new (At) Pointer(std::move(Ptrs[PI++]));
      else if (O.K == Owned::MemberPtr)
        new (At) MemberPointer(std::move(MemberPtrs[MI++]));
    }
}

/// The elements' own places at Dst: element descriptors know their index,
/// and the elements of a primitive array are marked initialized.
static void placeElements(const Relocation &R) {
  for (uint64_t I = 0; I != R.N; ++I) {
    if (R.Composite) {
      auto *ID = reinterpret_cast<InlineDescriptor *>(R.target(I));
      ID->Offset = unsigned(R.DstStart - R.Dst.Base + I * R.ES) + R.Head;
    } else {
      PtrView{R.Dst.Pointee, R.Dst.Base, R.Dst.Offset + I * R.ES}.initialize();
    }
  }
}

/// The places at Src the move did not cover no longer hold objects.
static void endSources(const Relocation &R) {
  bool SameBlock = R.Src.Pointee == R.Dst.Pointee;
  for (uint64_t I = 0; I != R.N; ++I) {
    uint64_t At0 = R.SrcStart + I * R.ES;
    if (SameBlock && At0 + R.ES > R.DstStart && At0 < R.DstStart + R.bytes())
      continue;
    for (const Owned &O : R.Per) {
      std::byte *At = R.source(I) + O.Offset;
      if (O.K == Owned::Ptr)
        new (At) Pointer();
      else if (O.K == Owned::MemberPtr)
        new (At) MemberPointer();
      else
        reinterpret_cast<InitMapPtr *>(At)->V = InitMapPtr::NoInitMapValue;
    }
    if (R.Composite)
      reinterpret_cast<InlineDescriptor *>(R.source(I))->LifeState =
          Lifetime::Ended;
  }
}

/// The pointers stored in the elements that point into them now point to
/// Dst. A pointer is into them if its base is (a pointer into one of them),
/// or if it is an element pointer of the source array at them.
static void retargetInnerPointers(const Relocation &R) {
  uint64_t Lo = R.SrcStart, Hi = R.SrcStart + R.bytes();
  int64_t Delta = int64_t(R.DstStart) - int64_t(R.SrcStart);
  for (uint64_t I = 0; I != R.N; ++I)
    for (const Owned &O : R.Per) {
      if (O.K != Owned::Ptr)
        continue;
      auto *P = reinterpret_cast<Pointer *>(R.target(I) + O.Offset);
      if (!P->isBlockPointer() || P->block() != R.Src.Pointee)
        continue;
      PtrView V = P->view();
      bool In = V.Base != R.Src.Base && V.Base >= Lo && V.Base < Hi;
      if (!In && !(V.Base == R.Src.Base && V.Offset != V.Base &&
                   !V.isElementPastEnd() && V.Offset >= Lo && V.Offset < Hi))
        continue;
      P->retarget(R.Dst.Pointee,
                  In ? unsigned(int64_t(V.Base) + Delta) : R.Dst.Base,
                  uint64_t(int64_t(V.Offset) + Delta));
    }
}

/// raw_relocate: the N objects at Src move to Dst bit for bit, with nothing
/// run; what they own is handed over, and the pointers stored in them that
/// point into them point to the same place at Dst. Pointers stored elsewhere
/// (a container's pointer to its storage) still point to Src, which is
/// freed as usual. The ranges may overlap (gtl's insert and erase use that);
/// nothing else is checked.
static bool relocate(InterpState &S, const CallExpr *Call, const Pointer &DstP,
                     const Pointer &SrcP, uint64_t N) {
  std::optional<PtrView> Dst = arrayElement(DstP), Src = arrayElement(SrcP);
  if (!Dst) {
    S.FFDiag(Call->getExprLoc(), diag::note_constexpr_raw_relocate) << 0;
    return false;
  }
  if (N == 0)
    return true;
  if (!Src) {
    S.FFDiag(Call->getExprLoc(), diag::note_constexpr_raw_relocate) << 1;
    return false;
  }
  Relocation R(*Src, *Dst, N);
  moveElements(R);
  placeElements(R);
  endSources(R);
  retargetInnerPointers(R);
  return true;
}

bool clang::interp::checkRawLeaks(InterpState &S) {
  RawMemory &Raw = *S.Raw;
  if (!S.checkingPotentialConstantExpression()) {
    // Each site once, with how many more allocations it made; the first few
    // in source order.
    llvm::DenseMap<SourceLocation, unsigned> Count;
    SmallVector<SourceLocation, 4> Sites;
    for (const auto &A : Raw.Allocations)
      if (Count[A.second]++ == 0)
        Sites.push_back(A.second);
    const SourceManager &SM = S.getASTContext().getSourceManager();
    llvm::sort(Sites, [&](SourceLocation A, SourceLocation B) {
      return SM.isBeforeInTranslationUnit(A, B);
    });
    // The first note is the evaluation's diagnostic; the others go with it.
    bool First = true;
    for (SourceLocation Loc : ArrayRef(Sites).take_front(3)) {
      (First ? S.CCEDiag(Loc, diag::note_constexpr_memory_leak)
             : S.Note(Loc, diag::note_constexpr_memory_leak))
          << (Count[Loc] - 1);
      First = false;
    }
  }
  for (const auto &A : Raw.Allocations)
    std::free(A.first);
  Raw.Allocations.clear();
  return false;
}

template <class T> static bool load(InterpState &S, const CallExpr *Call) {
  T V;
  std::memcpy(&V, addr(popInt(S, Call->getArg(0))), sizeof(T));
  pushInt(S, V, Call->getType());
  return true;
}

template <class T> static bool store(InterpState &S, const CallExpr *Call) {
  T V = T(popInt(S, Call->getArg(1)));
  std::memcpy(addr(popInt(S, Call->getArg(0))), &V, sizeof(T));
  return true;
}

static bool rawAlloc(InterpState &S, const CallExpr *Call) {
  void *P = allocateRaw(S, Call, popInt(S, Call->getArg(0)));
  if (!P)
    return false;
  pushInt(S, uint64_t(uintptr_t(P)), Call->getType());
  return true;
}

/// Frees only memory this evaluation allocated.
static bool rawFree(InterpState &S, const CallExpr *Call) {
  void *P = addr(popInt(S, Call->getArg(0)));
  if (!S.Raw || !S.Raw->Allocations.erase(P)) {
    S.FFDiag(Call->getExprLoc(), diag::note_invalid_subexpr_in_const_expr);
    return false;
  }
  std::free(P);
  return true;
}

static bool rawLoadInfo(InterpState &S, const CallExpr *Call) {
  uint64_t H;
  std::memcpy(&H, addr(popInt(S, Call->getArg(0))), sizeof(H));
  S.Stk.push<Reflect>(S.getRawMemory().reflection(H));
  return true;
}

static bool rawStoreInfo(InterpState &S, const CallExpr *Call) {
  uint64_t H = S.getRawMemory().handle(S.Stk.pop<Reflect>().getValue());
  std::memcpy(addr(popInt(S, Call->getArg(0))), &H, sizeof(H));
  return true;
}

/// raw_store_object (\p Store) and raw_load_object.
static bool rawObject(InterpState &S, const CallExpr *Call, bool Store) {
  Pointer Obj = S.Stk.pop<Pointer>();
  auto *A = static_cast<std::byte *>(addr(popInt(S, Call->getArg(0))));
  bool Ok =
      Obj.isBlockPointer() && Obj.isLive() &&
      (Store ? writeObjectToRaw(S, Obj, A) : readObjectFromRaw(S, A, Obj));
  if (!Ok)
    S.FFDiag(Call->getExprLoc(), diag::note_invalid_subexpr_in_const_expr);
  return Ok;
}

/// raw_store_range(address, first, n) (\p Store) and
/// raw_load_range(first, address, n).
static bool rawRange(InterpState &S, const CallExpr *Call, bool Store) {
  uint64_t N = popInt(S, Call->getArg(2));
  Pointer First = Store ? S.Stk.pop<Pointer>() : Pointer();
  uint64_t A = popInt(S, Call->getArg(Store ? 0 : 1));
  if (!Store)
    First = S.Stk.pop<Pointer>();
  auto *Raw = static_cast<std::byte *>(addr(A));
  bool Ok = Store ? writeRangeToRaw(S, First, N, Raw)
                  : readRangeFromRaw(S, Raw, First, N);
  if (!Ok)
    S.FFDiag(Call->getExprLoc(), diag::note_invalid_subexpr_in_const_expr);
  return Ok;
}

static bool rawRelocate(InterpState &S, const CallExpr *Call) {
  uint64_t N = popInt(S, Call->getArg(2));
  Pointer Src = S.Stk.pop<Pointer>();
  Pointer Dst = S.Stk.pop<Pointer>();
  return relocate(S, Call, Dst, Src, N);
}

static bool rawCopy(InterpState &S, const CallExpr *Call) {
  uint64_t N = popInt(S, Call->getArg(2));
  void *Src = addr(popInt(S, Call->getArg(1)));
  void *Dst = addr(popInt(S, Call->getArg(0)));
  if (N)
    std::memmove(Dst, Src, N);
  return true;
}

static bool rawSet(InterpState &S, const CallExpr *Call) {
  uint64_t N = popInt(S, Call->getArg(2));
  uint64_t V = popInt(S, Call->getArg(1));
  void *Dst = addr(popInt(S, Call->getArg(0)));
  if (N)
    std::memset(Dst, int(uint8_t(V)), N);
  return true;
}

/// -1, 0 or 1, as the first \p N bytes at \p A compare to those at \p B.
static uint64_t compareBytes(const void *A, const void *B, uint64_t N) {
  int C = N ? std::memcmp(A, B, N) : 0;
  return uint64_t(int64_t(C < 0 ? -1 : C > 0));
}

static bool rawCompare(InterpState &S, const CallExpr *Call) {
  uint64_t N = popInt(S, Call->getArg(2));
  void *B = addr(popInt(S, Call->getArg(1)));
  void *A = addr(popInt(S, Call->getArg(0)));
  pushInt(S, compareBytes(A, B, N), Call->getType());
  return true;
}

/// The index of the first byte \p V in the \p N bytes at \p A, or N.
static bool rawFind(InterpState &S, const CallExpr *Call) {
  uint64_t V = popInt(S, Call->getArg(2));
  uint64_t N = popInt(S, Call->getArg(1));
  uint64_t A = popInt(S, Call->getArg(0));
  const void *F = N ? std::memchr(addr(A), int(uint8_t(V)), N) : nullptr;
  pushInt(S, F ? uint64_t(uintptr_t(F)) - A : N, Call->getType());
  return true;
}

/// The index of the last byte \p V in the \p N bytes at \p A, or N.
static bool rawRfind(InterpState &S, const CallExpr *Call) {
  uint64_t V = popInt(S, Call->getArg(2));
  uint64_t N = popInt(S, Call->getArg(1));
  const auto *A =
      static_cast<const unsigned char *>(addr(popInt(S, Call->getArg(0))));
  uint64_t I = N;
  while (I != 0 && A[I - 1] != uint8_t(V))
    --I;
  pushInt(S, I ? I - 1 : N, Call->getType());
  return true;
}

/// raw_search(a, an, b, bn, pos): where the bytes of b are first in those of
/// a from pos, or all ones.
static bool rawSearch(InterpState &S, const CallExpr *Call) {
  uint64_t Pos = popInt(S, Call->getArg(4));
  uint64_t BN = popInt(S, Call->getArg(3)), B = popInt(S, Call->getArg(2));
  uint64_t AN = popInt(S, Call->getArg(1)), A = popInt(S, Call->getArg(0));
  size_t R = StringRef(static_cast<const char *>(addr(A)), AN)
                 .find(StringRef(static_cast<const char *>(addr(B)), BN), Pos);
  pushInt(S, R == StringRef::npos ? ~uint64_t(0) : uint64_t(R),
          Call->getType());
  return true;
}

static bool rawCopyFrom(InterpState &S, const CallExpr *Call) {
  uint64_t N = popInt(S, Call->getArg(2));
  Pointer Text = S.Stk.pop<Pointer>();
  uint64_t Dst = popInt(S, Call->getArg(0));
  if (!readChars(Text, N, static_cast<char *>(addr(Dst)))) {
    S.FFDiag(Call->getExprLoc(), diag::note_invalid_subexpr_in_const_expr);
    return false;
  }
  return true;
}

static bool rawCompareText(InterpState &S, const CallExpr *Call) {
  uint64_t N = popInt(S, Call->getArg(2));
  Pointer Text = S.Stk.pop<Pointer>();
  uint64_t A = popInt(S, Call->getArg(0));
  SmallString<64> Buf;
  Buf.resize(N);
  if (!readChars(Text, N, Buf.data())) {
    S.FFDiag(Call->getExprLoc(), diag::note_invalid_subexpr_in_const_expr);
    return false;
  }
  pushInt(S, compareBytes(addr(A), Buf.data(), N), Call->getType());
  return true;
}

/// The \p N bytes at an address as a string literal of the evaluator.
static bool rawView(InterpState &S, const CallExpr *Call) {
  uint64_t N = popInt(S, Call->getArg(1));
  uint64_t A = popInt(S, Call->getArg(0));
  ASTContext &C = S.getASTContext();
  StringRef Str(static_cast<const char *>(addr(A)), N);
  QualType ArrTy = C.getStringLiteralArrayType(C.CharTy, N);
  StringLiteral *SL =
      StringLiteral::Create(C, Str, StringLiteralKind::Ordinary,
                            /*Pascal=*/false, ArrTy, SourceLocation());
  Pointer Lit(SL, S.newStringID());
  S.Stk.push<Pointer>(Lit.asStringPointer().decay(), 0);
  return true;
}

bool clang::interp::InterpretRawBuiltin(InterpState &S, CodePtr OpPC,
                                        const CallExpr *Call,
                                        unsigned BuiltinID) {
  // A function checked for being a constant expression has no real
  // addresses.
  if (S.checkingPotentialConstantExpression())
    return false;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_raw_alloc:
    return rawAlloc(S, Call);
  case Builtin::BI__builtin_meta_raw_free:
    return rawFree(S, Call);
  case Builtin::BI__builtin_meta_raw_load8:
    return load<uint8_t>(S, Call);
  case Builtin::BI__builtin_meta_raw_load16:
    return load<uint16_t>(S, Call);
  case Builtin::BI__builtin_meta_raw_load32:
    return load<uint32_t>(S, Call);
  case Builtin::BI__builtin_meta_raw_load64:
    return load<uint64_t>(S, Call);
  case Builtin::BI__builtin_meta_raw_store8:
    return store<uint8_t>(S, Call);
  case Builtin::BI__builtin_meta_raw_store16:
    return store<uint16_t>(S, Call);
  case Builtin::BI__builtin_meta_raw_store32:
    return store<uint32_t>(S, Call);
  case Builtin::BI__builtin_meta_raw_store64:
    return store<uint64_t>(S, Call);
  case Builtin::BI__builtin_meta_raw_load_info:
    return rawLoadInfo(S, Call);
  case Builtin::BI__builtin_meta_raw_store_info:
    return rawStoreInfo(S, Call);
  case Builtin::BI__builtin_meta_raw_load_object:
  case Builtin::BI__builtin_meta_raw_store_object:
    return rawObject(S, Call,
                     BuiltinID == Builtin::BI__builtin_meta_raw_store_object);
  case Builtin::BI__builtin_meta_raw_store_range:
  case Builtin::BI__builtin_meta_raw_load_range:
    return rawRange(S, Call,
                    BuiltinID == Builtin::BI__builtin_meta_raw_store_range);
  case Builtin::BI__builtin_meta_raw_relocate:
    return rawRelocate(S, Call);
  case Builtin::BI__builtin_meta_raw_copy:
    return rawCopy(S, Call);
  case Builtin::BI__builtin_meta_raw_set:
    return rawSet(S, Call);
  case Builtin::BI__builtin_meta_raw_compare:
    return rawCompare(S, Call);
  case Builtin::BI__builtin_meta_raw_find:
    return rawFind(S, Call);
  case Builtin::BI__builtin_meta_raw_rfind:
    return rawRfind(S, Call);
  case Builtin::BI__builtin_meta_raw_search:
    return rawSearch(S, Call);
  case Builtin::BI__builtin_meta_raw_copy_from:
    return rawCopyFrom(S, Call);
  case Builtin::BI__builtin_meta_raw_compare_text:
    return rawCompareText(S, Call);
  case Builtin::BI__builtin_meta_raw_view:
    return rawView(S, Call);
  case Builtin::BI__builtin_meta_raw_gather:
    return InterpretRawGather(S, OpPC, Call);
  default:
    llvm_unreachable("not a raw builtin");
  }
}
