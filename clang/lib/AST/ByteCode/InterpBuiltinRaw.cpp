//===--- InterpBuiltinRaw.cpp - The std::meta::raw primitives ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The builtins of clang/include/clang/Basic/BuiltinsMetaRaw.td
// (recon/spec/behavior.md 17.6): unchecked memory outside the evaluator's
// object model. An address is a real address of this process, 64 bits on every
// target; nothing is checked, on purpose: whoever calls them guarantees their
// use. A reflection in raw memory is an 8-byte handle (RawMemory.h). Memory
// still allocated when an evaluation succeeds makes it fail (checkRawLeaks,
// from the CheckAllocations opcode); it is released with the InterpState
// either way.
//
//===----------------------------------------------------------------------===//

#include "InterpBuiltinMeta.h"
#include "InterpBuiltinBitCast.h"
#include "Interp.h"
#include "InterpState.h"
#include "InterpFrame.h"
#include "PrimType.h"
#include "RawMemory.h"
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
  INT_TYPE_SWITCH(*S.getContext().classify(QT),
                  { S.Stk.push<T>(T::from(V)); });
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
/// outside the system headers (std::meta::raw, the gtl containers) on the way to
/// raw_alloc, or the evaluated expression.
static SourceLocation allocationSite(InterpState &S, const CallExpr *Call) {
  const SourceManager &SM = S.getASTContext().getSourceManager();
  SourceLocation Loc = Call->getExprLoc();
  for (const InterpFrame *F = S.Current;
       SM.isInSystemHeader(SM.getExpansionLoc(Loc)); ) {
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

bool clang::interp::InterpretRawBuiltin(InterpState &S, CodePtr OpPC,
                                        const CallExpr *Call,
                                        unsigned BuiltinID) {
  // A function checked for being a constant expression has no real
  // addresses.
  if (S.checkingPotentialConstantExpression())
    return false;
  auto Arg = [&](unsigned I) { return Call->getArg(I); };
  QualType RT = Call->getType();

  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_raw_alloc: {
    void *P = allocateRaw(S, Call, popInt(S, Arg(0)));
    if (!P)
      return false;
    pushInt(S, uint64_t(uintptr_t(P)), RT);
    return true;
  }
  case Builtin::BI__builtin_meta_raw_free: {
    void *P = addr(popInt(S, Arg(0)));
    // Only memory this evaluation allocated.
    if (!S.Raw || !S.Raw->Allocations.erase(P)) {
      S.FFDiag(Call->getExprLoc(), diag::note_invalid_subexpr_in_const_expr);
      return false;
    }
    std::free(P);
    return true;
  }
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
  case Builtin::BI__builtin_meta_raw_load_info: {
    uint64_t H;
    std::memcpy(&H, addr(popInt(S, Arg(0))), sizeof(H));
    S.Stk.push<Reflect>(S.getRawMemory().reflection(H));
    return true;
  }
  case Builtin::BI__builtin_meta_raw_store_info: {
    uint64_t H = S.getRawMemory().handle(S.Stk.pop<Reflect>().getValue());
    std::memcpy(addr(popInt(S, Arg(0))), &H, sizeof(H));
    return true;
  }
  case Builtin::BI__builtin_meta_raw_load_object:
  case Builtin::BI__builtin_meta_raw_store_object: {
    Pointer Obj = S.Stk.pop<Pointer>();
    auto *A = static_cast<std::byte *>(addr(popInt(S, Arg(0))));
    bool Ok = Obj.isBlockPointer() && Obj.isLive() &&
              (BuiltinID == Builtin::BI__builtin_meta_raw_store_object
                   ? writeObjectToRaw(S, Obj, A)
                   : readObjectFromRaw(S, A, Obj));
    if (!Ok)
      S.FFDiag(Call->getExprLoc(), diag::note_invalid_subexpr_in_const_expr);
    return Ok;
  }
  case Builtin::BI__builtin_meta_raw_store_range:
  case Builtin::BI__builtin_meta_raw_load_range: {
    uint64_t N = popInt(S, Arg(2));
    bool Store = BuiltinID == Builtin::BI__builtin_meta_raw_store_range;
    Pointer First = Store ? S.Stk.pop<Pointer>() : Pointer();
    uint64_t A = popInt(S, Arg(Store ? 0 : 1));
    if (!Store)
      First = S.Stk.pop<Pointer>();
    auto *Raw = static_cast<std::byte *>(addr(A));
    bool Ok = Store ? writeRangeToRaw(S, First, N, Raw)
                    : readRangeFromRaw(S, Raw, First, N);
    if (!Ok)
      S.FFDiag(Call->getExprLoc(), diag::note_invalid_subexpr_in_const_expr);
    return Ok;
  }
  case Builtin::BI__builtin_meta_raw_copy: {
    uint64_t N = popInt(S, Arg(2));
    void *Src = addr(popInt(S, Arg(1)));
    void *Dst = addr(popInt(S, Arg(0)));
    if (N)
      std::memmove(Dst, Src, N);
    return true;
  }
  case Builtin::BI__builtin_meta_raw_set: {
    uint64_t N = popInt(S, Arg(2));
    uint64_t V = popInt(S, Arg(1));
    void *Dst = addr(popInt(S, Arg(0)));
    if (N)
      std::memset(Dst, int(uint8_t(V)), N);
    return true;
  }
  case Builtin::BI__builtin_meta_raw_compare: {
    uint64_t N = popInt(S, Arg(2));
    void *B = addr(popInt(S, Arg(1)));
    void *A = addr(popInt(S, Arg(0)));
    int C = N ? std::memcmp(A, B, N) : 0;
    pushInt(S, uint64_t(int64_t(C < 0 ? -1 : C > 0)), RT);
    return true;
  }
  case Builtin::BI__builtin_meta_raw_find: {
    uint64_t V = popInt(S, Arg(2));
    uint64_t N = popInt(S, Arg(1));
    uint64_t A = popInt(S, Arg(0));
    const void *F = N ? std::memchr(addr(A), int(uint8_t(V)), N) : nullptr;
    pushInt(S, F ? uint64_t(uintptr_t(F)) - A : N, RT);
    return true;
  }
  case Builtin::BI__builtin_meta_raw_search: {
    uint64_t Pos = popInt(S, Arg(4));
    uint64_t BN = popInt(S, Arg(3)), B = popInt(S, Arg(2));
    uint64_t AN = popInt(S, Arg(1)), A = popInt(S, Arg(0));
    size_t R = StringRef(static_cast<const char *>(addr(A)), AN)
                   .find(StringRef(static_cast<const char *>(addr(B)), BN),
                         Pos);
    pushInt(S, R == StringRef::npos ? ~uint64_t(0) : uint64_t(R), RT);
    return true;
  }
  case Builtin::BI__builtin_meta_raw_copy_from: {
    uint64_t N = popInt(S, Arg(2));
    Pointer Text = S.Stk.pop<Pointer>();
    uint64_t Dst = popInt(S, Arg(0));
    if (!readChars(Text, N, static_cast<char *>(addr(Dst)))) {
      S.FFDiag(Call->getExprLoc(), diag::note_invalid_subexpr_in_const_expr);
      return false;
    }
    return true;
  }
  case Builtin::BI__builtin_meta_raw_compare_text: {
    uint64_t N = popInt(S, Arg(2));
    Pointer Text = S.Stk.pop<Pointer>();
    uint64_t A = popInt(S, Arg(0));
    SmallString<64> Buf;
    Buf.resize(N);
    if (!readChars(Text, N, Buf.data())) {
      S.FFDiag(Call->getExprLoc(), diag::note_invalid_subexpr_in_const_expr);
      return false;
    }
    int C = N ? std::memcmp(addr(A), Buf.data(), N) : 0;
    pushInt(S, uint64_t(int64_t(C < 0 ? -1 : C > 0)), RT);
    return true;
  }
  case Builtin::BI__builtin_meta_raw_view: {
    uint64_t N = popInt(S, Arg(1));
    uint64_t A = popInt(S, Arg(0));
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
  case Builtin::BI__builtin_meta_raw_gather:
    return InterpretRawGather(S, OpPC, Call);
  default:
    llvm_unreachable("not a raw builtin");
  }
}
