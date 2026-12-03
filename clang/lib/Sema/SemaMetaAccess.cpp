//===--- SemaMetaAccess.cpp - Sema for metafunctions: Access --------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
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
// isAccessible and isAccessibleBase are adapted from MetaActionsImpl in
// bloomberg/clang-p2996, branch p2996, commit 562409c7942,
// clang/lib/Sema/SemaReflect.cpp (IsAccessible, lines 210-250;
// IsAccessibleBase, 252-268), for the current type AST (canonical tag types
// instead of getTypeForDecl).
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"

using namespace clang;

bool clang::checkMetaAccessCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                            bool &Handled) {
  // Every builtin of the group has an exact prototype.
  return false;
}

bool MetaSemaImpl::isAccessible(NamedDecl *Target, DeclContext *Ctx,
                                CXXRecordDecl *NamingCls) {
  // A member of a (possibly nested) anonymous struct or union, or an
  // enumerator of an unscoped enumeration, is checked as its enclosing member.
  while (Target && Target->getDeclContext() &&
         Target->getDeclContext() != NamingCls &&
         [](DeclContext *DC) {
           if (auto *RD = dyn_cast<CXXRecordDecl>(DC))
             return RD->isAnonymousStructOrUnion();
           return DC->isTransparentContext();
         }(Target->getDeclContext())) {
    // A member of a static anonymous union at namespace scope.
    if (isa<TranslationUnitDecl>(Target->getDeclContext()))
      return true;
    Target = cast<NamedDecl>(Target->getDeclContext());
  }

  auto *Cls = dyn_cast_or_null<CXXRecordDecl>(Target->getDeclContext());
  if (!Cls)
    return false;
  if (Cls != NamingCls &&
      !S.IsDerivedFrom(SourceLocation(), S.Context.getCanonicalTagType(NamingCls),
                       S.Context.getCanonicalTagType(Cls)))
    return false;
  // Clang's access checking cannot take an anonymous naming class.
  if (NamingCls->isAnonymousStructOrUnion())
    return true;

  Sema::ContextRAII SavedContext(S, Ctx, /*NewThis=*/false);
  return S.IsSimplyAccessible(Target, NamingCls, QualType());
}

bool MetaSemaImpl::isAccessibleBase(QualType BaseTy, QualType DerivedTy,
                                    const CXXBasePath &Path, DeclContext *Ctx,
                                    SourceLocation AccessLoc) {
  Sema::ContextRAII SavedContext(S, Ctx, /*NewThis=*/false);
  auto Undelayed = S.DelayedDiagnostics.pushUndelayed();
  Sema::AccessResult Result =
      S.CheckBaseClassAccess(AccessLoc, BaseTy, DerivedTy, Path, /*DiagID=*/0,
                             /*ForceCheck=*/true, /*ForceUnprivileged=*/false);
  S.DelayedDiagnostics.popUndelayed(Undelayed);
  return Result == Sema::AR_accessible;
}
