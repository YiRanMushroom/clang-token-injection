//===--- SemaMetaAccess.cpp - Sema for metafunctions: Access --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Sema for the access contexts metafunction builtins (G4): the checks of their calls
// and the MetaSemaImpl services the group uses.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"

using namespace clang;

bool clang::checkMetaAccessCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                            bool &Handled) {
  return false;
}

bool MetaSemaImpl::isAccessible(NamedDecl *Target, DeclContext *Ctx,
                                CXXRecordDecl *NamingCls) {
  return false; // Stub until G4.
}

bool MetaSemaImpl::isAccessibleBase(QualType BaseTy, QualType DerivedTy,
                                    const CXXBasePath &Path, DeclContext *Ctx,
                                    SourceLocation AccessLoc) {
  return false; // Stub until G4.
}
