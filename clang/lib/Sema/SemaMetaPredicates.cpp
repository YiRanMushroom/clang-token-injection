//===--- SemaMetaPredicates.cpp - Sema for metafunctions: Predicates ------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Sema for the predicates on reflections metafunction builtins (G2): the checks of their calls
// and the MetaSemaImpl services the group uses.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/AST/ASTLambda.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"

using namespace clang;

bool clang::checkMetaPredicatesCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                            bool &Handled) {
  return false;
}

// Adapted from bloomberg/clang-p2996, branch p2996, commit 562409c7942,
// clang/lib/Sema/SemaReflect.cpp:380-389 (MetaActionsImpl::
// EnsureInstantiationOfExceptionSpec); ResolveExceptionSpec covers both the
// uninstantiated and the unevaluated case.
CXXRecordDecl *
MetaSemaImpl::findInstantiationPattern(SourceLocation Loc,
                                       ClassTemplateSpecializationDecl *Spec) {
  return S.findClassTemplateSpecializationPattern(Loc, Spec);
}

QualType MetaSemaImpl::knownTypeOfReadLocal(const ValueDecl *D) {
  return S.TokenInjection().knownTypeOf(D);
}

void MetaSemaImpl::noteSourceLocationOf(SourceLocation Loc) {
  S.TokenInjection().noteSourceLocationOf(Loc);
}

void MetaSemaImpl::deduceReturnType(SourceLocation Loc, FunctionDecl *FD) {
  if (!FD->getReturnType()->isUndeducedType())
    return;
  // A function being defined (the evaluation is in its body) is deduced at
  // its first return, not here (recon/spec/behavior.md 3.3a).
  const FunctionDecl *Callee = FD;
  if (isLambdaConversionOperator(FD))
    Callee = cast<CXXMethodDecl>(FD)->getParent()->getLambdaCallOperator();
  for (DeclContext *DC = S.CurContext; DC; DC = DC->getParent())
    if (const auto *Enclosing = dyn_cast<FunctionDecl>(DC))
      if (Enclosing->getCanonicalDecl() == Callee->getCanonicalDecl() ||
          Enclosing->getCanonicalDecl() == FD->getCanonicalDecl())
        return;
  S.DeduceReturnType(FD, Loc, /*Diagnose=*/false);
}

void MetaSemaImpl::ensureInstantiationOfExceptionSpec(SourceLocation Loc,
                                                      FunctionDecl *FD) {
  if (const auto *Proto = FD->getType()->getAs<FunctionProtoType>())
    S.ResolveExceptionSpec(Loc, Proto);
}
