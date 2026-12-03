//===--- MetaTest.cpp - Metafunctions: infrastructure tests ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Builtins that test the metafunction infrastructure (R0): one per argument
// and result shape of the calling convention, so that the adapters of both
// evaluators are exercised by clang/test/Reflection/builtins/.
// Builtins: clang/include/clang/Basic/BuiltinsMetaTest.td.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include <string>

using namespace clang;
using namespace clang::meta;

static bool evaluateTestSum(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                            APValue &Result) {
  uint64_t Count = Args[1].getInt().getZExtValue();
  SmallVector<APValue, 8> Elems;
  if (!Ctx.readArray(0, Count, Elems))
    return false;
  int64_t Sum = 0;
  for (const APValue &E : Elems)
    Sum += E.getInt().getSExtValue();
  Result = Ctx.makeInt(static_cast<uint64_t>(Sum));
  return true;
}

static bool evaluateTestCountA(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                               APValue &Result) {
  std::string Str;
  if (!Ctx.readString(0, Args[1].getInt().getZExtValue(), Str))
    return false;
  Result = Ctx.makeInt(llvm::count(Str, 'a'));
  return true;
}

static bool evaluateTestSizeof(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                               APValue &Result) {
  QualType T = Args[0].getType()->getPointeeType();
  if (T->isIncompleteType() || T->isFunctionType())
    return Ctx.failUnsupported();
  Result = Ctx.makeInt(
      Ctx.getASTContext().getTypeSizeInChars(T).getQuantity());
  return true;
}

static bool evaluateTestIsVariable(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                   APValue &Result) {
  const APValue &V = Args[0].getValue();
  bool IsVar = false;
  if (Args[0].isGLValue() && V.isLValue()) {
    const auto *VD = V.getLValueBase().dyn_cast<const ValueDecl *>();
    IsVar = VD && isa<VarDecl>(VD) && V.getLValueOffset().isZero() &&
            (!V.hasLValuePath() || V.getLValuePath().empty());
  }
  Result = Ctx.makeBool(IsVar);
  return true;
}

bool meta::evaluateMetaTest(unsigned BuiltinID, MetaContext &Ctx,
                            ArrayRef<MetaArg> Args, APValue &Result,
                            bool &Handled) {
  Handled = true;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_test_info:
    // A reflection of a namespace violates its precondition: tests the error
    // funnel (a note, or std::meta::exception with C++26 exceptions; R10C).
    if (ReflectionValue R = Args[0].getValue().getReflection();
        R.getKind() == ReflectionKind::Namespace)
      return failExpectedReflection(Ctx, "a type or a declaration", R);
    Result = Args[0].getValue();
    return true;
  case Builtin::BI__builtin_meta_test_int:
    Result = Ctx.makeInt(
        static_cast<uint64_t>(Args[0].getInt().getSExtValue() + 1));
    return true;
  case Builtin::BI__builtin_meta_test_sum:
    return evaluateTestSum(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_test_count_a:
    return evaluateTestCountA(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_test_sizeof:
    return evaluateTestSizeof(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_test_is_variable:
    return evaluateTestIsVariable(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_test_string:
    Result = Ctx.makeStaticString(std::to_string(Args[0].getInt().getSExtValue()),
                                  Ctx.getASTContext().CharTy);
    return true;
  case Builtin::BI__builtin_meta_test_requires_sema:
    if (!Ctx.requireMetaSema())
      return false;
    Result = Ctx.makeBool(true);
    return true;
  default:
    // __builtin_meta_test_unimplemented falls through to the dispatcher's
    // "not implemented" note.
    Handled = false;
    return false;
  }
}
