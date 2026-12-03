//===--- SemaTokenInjection.cpp - Semantic analysis for token injection ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the Sema part of the token injection extension.
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Sema/Sema.h"

using namespace clang;

SemaTokenInjection::SemaTokenInjection(Sema &S) : SemaBase(S) {}

SemaTokenInjection::~SemaTokenInjection() = default;

ExprResult SemaTokenInjection::CheckBuiltinFunctionCall(unsigned BuiltinID,
                                                        CallExpr *TheCall) {
  return TheCall;
}
