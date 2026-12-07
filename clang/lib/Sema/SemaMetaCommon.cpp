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
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/Template.h"

using namespace clang;

/// Whether the constraint-satisfaction context \p Entity is the function
/// \p FD itself or the template or member it was instantiated from.
static bool isConstraintEntityOf(const Decl *Entity, const FunctionDecl *FD) {
  if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(Entity))
    Entity = FTD->getTemplatedDecl();
  for (const FunctionDecl *F : std::initializer_list<const FunctionDecl *>
       {FD, FD->getTemplateInstantiationPattern(),
        FD->getInstantiatedFromMemberFunction(),
        FD->getPrimaryTemplate() ? FD->getPrimaryTemplate()->getTemplatedDecl()
                                 : nullptr})
    if (F && F->getCanonicalDecl() == Entity->getCanonicalDecl())
      return true;
  return false;
}

Decl *MetaSemaImpl::currentAccessScope() {
  // While the requires-clause of a function is checked, CurContext is that
  // function (its parameters are in scope), but the clause is not in the
  // function's body: the scope is the one the function is declared in (P2996
  // [meta.reflection.access.context] example: the requires-clause of a
  // member function of TCls<R> has scope TCls<R>; as the GCC fork,
  // p2996-18).
  if (const auto *FD = dyn_cast<FunctionDecl>(S.CurContext)) {
    for (const Sema::CodeSynthesisContext &C :
         llvm::reverse(S.CodeSynthesisContexts)) {
      if (C.Kind != Sema::CodeSynthesisContext::ConstraintsCheck)
        continue;
      if (C.Entity && isConstraintEntityOf(C.Entity, FD))
        return Decl::castFromDeclContext(FD->getDeclContext());
      break;
    }
  }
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
  // A member enumeration of a class template specialization whose underlying
  // type is fixed is complete without its definition; its definition (with
  // its enumerators) is instantiated when it is needed ([temp.inst]).
  if (auto *ED = T->getAsEnumDecl(); ED && !ED->getDefinition())
    if (EnumDecl *Pattern = ED->getInstantiatedFromMemberEnum())
      if (ED->getMemberSpecializationInfo()->getTemplateSpecializationKind() !=
          TSK_ExplicitSpecialization)
        S.InstantiateEnum(Loc, ED, Pattern, S.getTemplateInstantiationArgs(ED),
                          TSK_ImplicitInstantiation);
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
