//===--- SemaMetaVectors.cpp - Checks of the gtl::vector builtins --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The builtins of clang/include/clang/Basic/BuiltinsMetaVectors.td need no
// checks beyond their prototypes.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"

using namespace clang;

bool clang::checkMetaVectorsCall(Sema &S, unsigned BuiltinID,
                                 CallExpr *TheCall, bool &Handled) {
  return false;
}
