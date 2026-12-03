//===--- SemaMetaCommon.cpp - General Sema services for metafunctions -----===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  The general MetaSemaImpl services (point of evaluation, lookup, completion,
//  diagnostics) and the dispatch of the Sema-side checks of metafunction
//  builtin calls to the groups. currentAccessScope() is adapted from
//  MetaActionsImpl::CurrentCtx in bloomberg/clang-p2996, branch p2996, commit 562409c7942,
//  clang/lib/Sema/SemaReflect.cpp; the other functions are new.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/DeclBase.h"
#include "clang/AST/Expr.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/Sema.h"

using namespace clang;

Decl *MetaSemaImpl::currentAccessScope() {
  return Decl::castFromDeclContext(S.CurContext);
}

bool MetaSemaImpl::lookupQualified(DeclContext *DC, DeclarationName Name,
                                   SmallVectorImpl<NamedDecl *> &Results) {
  LookupResult R(S, DeclarationNameInfo(Name, SourceLocation()),
                 Sema::LookupOrdinaryName);
  if (!S.LookupQualifiedName(R, DC))
    return false;
  Results.append(R.begin(), R.end());
  return !Results.empty();
}

bool MetaSemaImpl::requireCompleteType(SourceLocation Loc, QualType T) {
  return S.isCompleteType(Loc, T);
}

void MetaSemaImpl::diagnoseAt(SourceLocation Loc, const PartialDiagnostic &PD) {
  S.Diag(Loc, PD);
}

ExprResult clang::checkMetaBuiltinCall(Sema &S, unsigned BuiltinID,
                                       CallExpr *TheCall) {
  bool Handled = false;
#define META_GROUP(Name)                                                       \
  if (checkMeta##Name##Call(S, BuiltinID, TheCall, Handled))                   \
    return ExprError();                                                        \
  if (Handled)                                                                 \
    return TheCall;
#include "clang/AST/MetaGroups.def"
  return TheCall;
}
