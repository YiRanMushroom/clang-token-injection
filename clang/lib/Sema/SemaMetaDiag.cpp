//===--- SemaMetaDiag.cpp - Sema for metafunctions: Diag ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Sema for the compile-time diagnostics (__builtin_constexpr_diag) metafunction builtins (R12): the checks of their calls
// and the MetaSemaImpl services the group uses.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"

using namespace clang;

bool clang::checkMetaDiagCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                            bool &Handled) {
  return false;
}
