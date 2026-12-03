//===--- MetaPredicates.cpp - Metafunctions: Predicates -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The predicate metafunction builtins (G2: is_*, has_* on reflections), for
// both constant evaluators.
// Builtins: clang/include/clang/Basic/BuiltinsMetaPredicates.td.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/Basic/Builtins.h"

using namespace clang;
using namespace clang::meta;

bool meta::evaluateMetaPredicates(unsigned BuiltinID, MetaContext &Ctx,
                                  ArrayRef<MetaArg> Args, APValue &Result,
                                  bool &Handled) {
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_is_type:
    Handled = true;
    Result = Ctx.makeBool(Args[0].getReflection().isType());
    return true;
  default:
    return false;
  }
}
