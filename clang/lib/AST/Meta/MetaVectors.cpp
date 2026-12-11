//===--- MetaVectors.cpp - Metafunctions: gtl::vector<info> --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The operations of gtl::vector<std::meta::info> (recon/spec/behavior.md
// 17.6, clang/include/clang/Basic/BuiltinsMetaVectors.td). A vector's
// elements are a template parameter object of type const info[n]: read
// directly from its value, made in C++ and handed back as a pointer to its
// first element. Other arrays (a std::vector's buffer) are read through the
// evaluator.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticMeta.h"

using namespace clang;
using namespace clang::meta;

static uint64_t sizeArg(ArrayRef<MetaArg> Args, unsigned I) {
  return Args[I].getInt().getZExtValue();
}

/// The template parameter object array whose element \p Index the pointer
/// value \p P designates, if it is one.
static const APValue *vectorArray(const APValue &P, uint64_t &Index) {
  if (!P.isLValue() || P.isNullPointer() || !P.hasLValuePath())
    return nullptr;
  const auto *TPO = dyn_cast_if_present<TemplateParamObjectDecl>(
      P.getLValueBase().dyn_cast<const ValueDecl *>());
  if (!TPO || !TPO->getValue().isArray())
    return nullptr;
  ArrayRef<APValue::LValuePathEntry> Path = P.getLValuePath();
  Index = Path.empty() ? 0 : Path.back().getAsArrayIndex();
  if (Path.size() > 1)
    return nullptr;
  return &TPO->getValue();
}

/// The \p N reflections pointer argument \p P points to.
static bool readElems(MetaContext &Ctx, ArrayRef<MetaArg> Args, unsigned P,
                      uint64_t N, SmallVectorImpl<ReflectionValue> &Out) {
  if (N == 0)
    return true;
  uint64_t Index = 0;
  if (const APValue *Arr = vectorArray(Args[P].getValue(), Index)) {
    if (Index + N > Arr->getArraySize()) {
      Ctx.fail(diag::note_meta_library_error)
          << "gtl::vector: position out of range";
      return false;
    }
    for (uint64_t I = 0; I != N; ++I)
      Out.push_back(Arr->getArrayInitializedElt(Index + I).getReflection());
    return true;
  }
  SmallVector<APValue, 16> Elems;
  if (!Ctx.readArray(P, N, Elems))
    return false;
  for (const APValue &E : Elems)
    Out.push_back(E.getReflection());
  return true;
}

/// A pointer to the first element of a new vector holding \p Elems (null
/// for none).
static APValue makeVector(MetaContext &Ctx, ArrayRef<ReflectionValue> Elems) {
  ASTContext &C = Ctx.getASTContext();
  if (Elems.empty())
    return APValue(APValue::LValueBase(), CharUnits::Zero(),
                   APValue::NoLValuePath(), /*IsNullPtr=*/true);
  QualType ElemTy = Ctx.getResultType()->getPointeeType().getUnqualifiedType();
  APValue Array(APValue::UninitArray(), Elems.size(), Elems.size());
  for (size_t I = 0; I != Elems.size(); ++I)
    Array.getArrayInitializedElt(I) = APValue(Elems[I]);
  QualType ArrTy = C.getConstantArrayType(
      ElemTy, llvm::APInt(C.getTypeSize(C.getSizeType()), Elems.size()),
      nullptr, ArraySizeModifier::Normal, 0);
  const TemplateParamObjectDecl *TPO = C.getTemplateParamObjectDecl(ArrTy, Array);
  APValue::LValuePathEntry Path[] = {APValue::LValuePathEntry::ArrayIndex(0)};
  return APValue(APValue::LValueBase(TPO), CharUnits::Zero(), Path,
                 /*OnePastTheEnd=*/false);
}

static bool outOfRange(MetaContext &Ctx) {
  Ctx.fail(diag::note_meta_library_error) << "gtl::vector: position out of range";
  return false;
}

static bool evaluateVectorOp(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                             APValue &Result) {
  uint64_t Op = sizeArg(Args, 0), Pos = sizeArg(Args, 5), N = sizeArg(Args, 6);
  SmallVector<ReflectionValue, 32> A, B, R;
  switch (Op) {
  case 0: // splice
    if (!readElems(Ctx, Args, 1, sizeArg(Args, 2), A) ||
        !readElems(Ctx, Args, 3, sizeArg(Args, 4), B))
      return false;
    if (Pos > A.size() || N > A.size() - Pos)
      return outOfRange(Ctx);
    R.append(A.begin(), A.begin() + Pos);
    R.append(B.begin(), B.end());
    R.append(A.begin() + Pos + N, A.end());
    break;
  case 1: // slice
    if (!readElems(Ctx, Args, 1, sizeArg(Args, 2), A))
      return false;
    if (Pos > A.size() || N > A.size() - Pos)
      return outOfRange(Ctx);
    R.append(A.begin() + Pos, A.begin() + Pos + N);
    break;
  case 2: // fill
    if (!readElems(Ctx, Args, 3, 1, B))
      return false;
    R.assign(N, B[0]);
    break;
  default:
    return Ctx.failUnsupported();
  }
  Result = makeVector(Ctx, R);
  return true;
}

static bool evaluateVectorGather(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                 APValue &Result) {
  uint64_t Q = sizeArg(Args, 1);
  if (Q > uint64_t(MemberQuery::Last))
    return Ctx.failUnsupported();
  SmallVector<ReflectionValue, 32> Out;
  if (!gatherMembers(Ctx, Args[0].getReflection(), MemberQuery(Q),
                     Args[2].getReflection(), Args[3].getReflection(), Out))
    return false;
  Result = makeVector(Ctx, Out);
  return true;
}

static bool evaluateVectorSize(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                               APValue &Result) {
  const APValue &P = Args[0].getValue();
  uint64_t Index = 0;
  uint64_t N = 0;
  if (const APValue *Arr = vectorArray(P, Index))
    N = Arr->getArraySize() - Index;
  else if (!P.isLValue() || !P.isNullPointer())
    return Ctx.failUnsupported();
  Result = Ctx.makeInt(N);
  return true;
}

bool meta::evaluateMetaVectors(unsigned BuiltinID, MetaContext &Ctx,
                               ArrayRef<MetaArg> Args, APValue &Result,
                               bool &Handled) {
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_vector_op:
    Handled = true;
    return evaluateVectorOp(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_vector_gather:
    Handled = true;
    return evaluateVectorGather(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_vector_size:
    Handled = true;
    return evaluateVectorSize(Ctx, Args, Result);
  default:
    return false;
  }
}
