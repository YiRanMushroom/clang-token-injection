//===--- SemaMetaSubstitute.cpp - Sema for metafunctions: Substitute ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Sema for the substitute, extract and reflect_constant metafunction builtins (G6): the checks of their calls
// and the MetaSemaImpl services the group uses.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"

using namespace clang;

bool clang::checkMetaSubstituteCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                            bool &Handled) {
  return false;
}

bool MetaSemaImpl::checkTemplateArgumentList(
    TemplateDecl *TD, SmallVectorImpl<TemplateArgument> &TArgs,
    bool SuppressDiagnostics, SourceLocation InstantiateLoc) {
  return false; // Stub until G6.
}

QualType MetaSemaImpl::substitute(TypeAliasTemplateDecl *TD,
                                  ArrayRef<TemplateArgument> TArgs,
                                  SourceLocation InstantiateLoc) {
  return QualType(); // Stub until G6.
}

QualType MetaSemaImpl::substitute(ClassTemplateDecl *TD,
                                  ArrayRef<TemplateArgument> TArgs,
                                  SourceLocation InstantiateLoc) {
  return QualType(); // Stub until G6.
}

FunctionDecl *MetaSemaImpl::substitute(FunctionTemplateDecl *TD,
                                       ArrayRef<TemplateArgument> TArgs,
                                       SourceLocation InstantiateLoc) {
  return nullptr; // Stub until G6.
}

VarDecl *MetaSemaImpl::substitute(VarTemplateDecl *TD,
                                  ArrayRef<TemplateArgument> TArgs,
                                  SourceLocation InstantiateLoc) {
  return nullptr; // Stub until G6.
}

Expr *MetaSemaImpl::substitute(ConceptDecl *TD,
                               ArrayRef<TemplateArgument> TArgs,
                               SourceLocation InstantiateLoc) {
  return nullptr; // Stub until G6.
}
