//===--- SemaMetaMembers.cpp - Sema for metafunctions: Members ------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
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
// The services are adapted from MetaActionsImpl in bloomberg/clang-p2996,
// branch p2996, commit 562409c7942, clang/lib/Sema/SemaReflect.cpp:
// EnsureInstantiated (lines 270-338), HasSatisfiedConstraints (340-348) and
// EnsureDeclarationOfImplicitMembers (376-378). Differences: a
// specialization whose constraints are not satisfied gives false (the fork
// gives true), and so does a class whose instantiation fails.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/Template.h"

using namespace clang;

bool clang::checkMetaMembersCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                            bool &Handled) {
  // Every builtin of the group has an exact prototype.
  return false;
}

bool MetaSemaImpl::ensureInstantiated(Decl *D, SourceRange Range) {
  auto ConstraintsSatisfied = [&](TemplateDecl *TD,
                                  ArrayRef<TemplateArgument> TArgs) {
    MultiLevelTemplateArgumentList MLTAL(TD, TArgs, /*Final=*/false);
    return !S.EnsureTemplateArgumentListConstraints(TD, MLTAL, Range);
  };

  // A static data member of a specialization that is not yet referenced.
  if (auto *VD = dyn_cast<VarDecl>(D); VD && VD->hasGlobalStorage())
    S.MarkVariableReferenced(Range.getBegin(), VD);

  if (auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(D);
      CTSD && !CTSD->isCompleteDefinition()) {
    if (!ConstraintsSatisfied(CTSD->getSpecializedTemplate(),
                              CTSD->getTemplateArgs().asArray()))
      return false;
    // Complete the specialization with ordinary implicit-instantiation
    // semantics, as Sema::RequireCompleteTypeImpl does: member declarations
    // are instantiated, member definitions stay subject to odr-use-driven
    // instantiation.
    return !S.InstantiateClassTemplateSpecialization(
        Range.getBegin(), CTSD, TSK_ImplicitInstantiation,
        /*Complain=*/false, CTSD->hasStrictPackMatch());
  }

  if (auto *RD = dyn_cast<CXXRecordDecl>(D);
      RD && !RD->isCompleteDefinition() && !RD->isBeingDefined() &&
      !RD->isDependentContext() && RD->getInstantiatedFromMemberClass()) {
    // A member class of an instantiated class template: complete it as
    // Sema::RequireCompleteTypeImpl would.
    MemberSpecializationInfo *MSI = RD->getMemberSpecializationInfo();
    assert(MSI && "missing member specialization information");
    if (MSI->getTemplateSpecializationKind() == TSK_ExplicitSpecialization)
      return true;
    return !S.InstantiateClass(Range.getBegin(), RD,
                               RD->getInstantiatedFromMemberClass(),
                               S.getTemplateInstantiationArgs(RD),
                               TSK_ImplicitInstantiation, /*Complain=*/false);
  }

  if (auto *VTSD = dyn_cast<VarTemplateSpecializationDecl>(D);
      VTSD &&
      VTSD->getTemplateSpecializationKind() == TSK_ImplicitInstantiation) {
    // (The fork tests isCompleteDefinition, which trunk's
    // VarTemplateSpecializationDecl lacks; instantiating the definition does
    // nothing if it already is.)
    if (!ConstraintsSatisfied(VTSD->getSpecializedTemplate(),
                              VTSD->getTemplateArgs().asArray()))
      return false;
    S.InstantiateVariableDefinition(Range.getBegin(), VTSD,
                                    /*Recursive=*/true,
                                    /*DefinitionRequired=*/true);
    return true;
  }

  if (auto *FD = dyn_cast<FunctionDecl>(D);
      FD && FD->isTemplateInstantiation()) {
    if (const TemplateArgumentList *TArgs = FD->getTemplateSpecializationArgs())
      if (!ConstraintsSatisfied(FD->getPrimaryTemplate(), TArgs->asArray()))
        return false;
    S.InstantiateFunctionDefinition(Range.getBegin(), FD, /*Recursive=*/true,
                                    /*DefinitionRequired=*/true);
  }
  return true;
}

void MetaSemaImpl::ensureDeclarationOfImplicitMembers(CXXRecordDecl *RD) {
  S.ForceDeclarationOfImplicitMembers(RD);
}

bool MetaSemaImpl::hasSatisfiedConstraints(FunctionDecl *FD) {
  if (!FD->getTrailingRequiresClause())
    return true;
  ConstraintSatisfaction Satisfaction;
  return !S.CheckFunctionConstraints(FD, Satisfaction, SourceLocation(),
                                     /*ForOverloadResolution=*/false) &&
         Satisfaction.IsSatisfied;
}
