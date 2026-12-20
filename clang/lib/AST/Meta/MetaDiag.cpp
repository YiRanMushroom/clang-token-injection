//===--- MetaDiag.cpp - Metafunctions: Diag -------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The compile-time diagnostics (__builtin_constexpr_diag) metafunction
// builtins, for both constant evaluators.
// Builtins: clang/include/clang/Basic/BuiltinsMetaDiag.td.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/Basic/Builtins.h"

using namespace clang;
using namespace clang::meta;

/// library_error(what, len): an error <meta> detects itself always fails,
/// with the text as the note (thrown as std::meta::exception when exceptions
/// are enabled, like every metafunction error).
static bool evaluateLibraryError(MetaContext &Ctx, ArrayRef<MetaArg> Args) {
  std::string What;
  if (!Ctx.readString(0, Args[1].getInt().getZExtValue(), What))
    return false;
  Ctx.fail(diag::note_meta_library_error) << What;
  return false;
}

bool meta::evaluateMetaDiag(unsigned BuiltinID, MetaContext &Ctx,
                            ArrayRef<MetaArg> Args, APValue &Result,
                            bool &Handled) {
  // One case per builtin of the group, in this form:
  //   case Builtin::BI__builtin_meta_<name>:
  //     Handled = true;
  //     return evaluate<Name>(Ctx, Args, Result);
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_library_error:
    Handled = true;
    return evaluateLibraryError(Ctx, Args);
  default:
    return false;
  }
}
