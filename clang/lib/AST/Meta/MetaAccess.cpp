//===--- MetaAccess.cpp - Metafunctions: Access ---------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The access contexts metafunction builtins (G4), for both constant evaluators.
// Builtins: clang/include/clang/Basic/BuiltinsMetaAccess.td.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/Basic/Builtins.h"

using namespace clang;
using namespace clang::meta;

bool meta::evaluateMetaAccess(unsigned BuiltinID, MetaContext &Ctx,
                          ArrayRef<MetaArg> Args, APValue &Result,
                          bool &Handled) {
  // One case per builtin of the group, in this form:
  //   case Builtin::BI__builtin_meta_<name>:
  //     Handled = true;
  //     return evaluate<Name>(Ctx, Args, Result);
  return false;
}

// G3 -> G4 (MetaEval.h): the access check of the member queries. G4 replaces
// this stub with [meta.reflection.access.queries] is_accessible; until then
// the member queries work in the unchecked context only
// (access_context::unchecked(), which never gets here).
bool meta::isAccessibleIn(MetaContext &Ctx, ReflectionValue R,
                          ReflectionValue Scope, ReflectionValue Designating,
                          bool &Accessible) {
  return Ctx.failNotImplemented();
}
