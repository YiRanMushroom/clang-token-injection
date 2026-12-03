//===--- SemaMetaMembers.cpp - Sema for metafunctions: Members ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Sema for the members, scopes and templates metafunction builtins (G3): the checks of their calls
// and the MetaSemaImpl services the group uses.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"

using namespace clang;

bool clang::checkMetaMembersCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                            bool &Handled) {
  return false;
}

bool MetaSemaImpl::ensureInstantiated(Decl *D, SourceRange Range) {
  return false; // Stub until G3.
}

void MetaSemaImpl::ensureDeclarationOfImplicitMembers(CXXRecordDecl *RD) {
  // Stub until G3.
}

bool MetaSemaImpl::hasSatisfiedConstraints(FunctionDecl *FD) {
  return false; // Stub until G3.
}
