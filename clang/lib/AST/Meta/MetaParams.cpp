//===--- MetaParams.cpp - Metafunctions: Params ---------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The function parameters (P3096) metafunction builtins (R8), for both constant evaluators.
// Builtins: clang/include/clang/Basic/BuiltinsMetaParams.td.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/Basic/Builtins.h"

using namespace clang;
using namespace clang::meta;

bool meta::evaluateMetaParams(unsigned BuiltinID, MetaContext &Ctx,
                          ArrayRef<MetaArg> Args, APValue &Result,
                          bool &Handled) {
  // One case per builtin of the group, in this form:
  //   case Builtin::BI__builtin_meta_<name>:
  //     Handled = true;
  //     return evaluate<Name>(Ctx, Args, Result);
  return false;
}
