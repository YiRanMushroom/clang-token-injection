//===--- SemaMetaTest.cpp - Sema for metafunctions: infrastructure tests --===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Sema for the builtins that test the metafunction infrastructure (R0): the
// checks of the CustomTypeChecking ones.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticMeta.h"
#include "clang/Sema/Sema.h"

using namespace clang;

bool clang::checkMetaTestCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                              bool &Handled) {
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_test_sizeof: {
    // A dummy 'T *' argument whose type carries T.
    Handled = true;
    if (S.checkArgCount(TheCall, 1))
      return true;
    ExprResult Arg = S.DefaultFunctionArrayLvalueConversion(TheCall->getArg(0));
    if (Arg.isInvalid())
      return true;
    if (!Arg.get()->getType()->isPointerType())
      return S.Diag(Arg.get()->getExprLoc(),
                    diag::err_meta_builtin_requires_pointer_argument)
             << 1 << S.Context.BuiltinInfo.getQuotedName(BuiltinID)
             << Arg.get()->getType();
    TheCall->setArg(0, Arg.get());
    return false;
  }
  case Builtin::BI__builtin_meta_test_is_variable:
    // An lvalue argument, passed as is.
    Handled = true;
    return S.checkArgCount(TheCall, 1);
  default:
    return false;
  }
}
