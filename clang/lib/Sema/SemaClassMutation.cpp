//===--- SemaClassMutation.cpp - Edits of a class being defined -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the edits of a class that is being defined which token
// injection needs (add_base, and the removal of a member by its own
// decorator): the mechanism, and the test-only builtin that drives it
// (__builtin_ti_test_generic3). The design and the code follow the phase-0
// spike S3 of this project (branch spike/class-mutation, commit
// 8134ee660a7e), where a test-only pragma drove the same mechanism.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Sema/CXXFieldCollector.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "llvm/ADT/STLExtras.h"

using namespace clang;

/// The Microsoft 'abstract' class-virt-specifier sets Abstract directly
/// (ActOnStartCXXMemberDeclarations). While the class is being defined the
/// only other source is a pure virtual member, so this must be asked before
/// an edit.
static bool hasExplicitAbstract(const CXXRecordDecl *RD) {
  return RD->isAbstract() &&
         llvm::none_of(RD->methods(), [](const CXXMethodDecl *M) {
           return M->isPureVirtual();
         });
}

bool SemaTokenInjection::addBaseToOpenClass(CXXRecordDecl *RD,
                                            CXXBaseSpecifier *Base) {
  assert(RD->isBeingDefined() && !RD->isLambda() &&
         !RD->isDependentContext() && "bases are added to an open class");
  Sema &S = SemaRef;
  bool KeepAbstract = hasExplicitAbstract(RD);
  // Attach all bases again: AttachBaseSpecifiers diagnoses a duplicate (and
  // keeps the other bases) and calls setBases, whose flags only accumulate;
  // they are recomputed below.
  SmallVector<CXXBaseSpecifier *, 8> All;
  for (const CXXBaseSpecifier &B : RD->bases())
    All.push_back(new (getASTContext()) CXXBaseSpecifier(B));
  All.push_back(Base);
  bool Invalid = S.AttachBaseSpecifiers(RD, All);
  // Members declared before the base was added may override its virtual
  // functions. AddOverriddenMethods skips the overrides already recorded.
  for (CXXMethodDecl *MD : RD->methods())
    if (!isa<CXXConstructorDecl>(MD) && !MD->isStatic())
      S.AddOverriddenMethods(RD, MD);
  // Also clears IsParsingBaseSpecifiers.
  RD->recomputeDefinitionData(KeepAbstract);
  return !Invalid;
}

bool SemaTokenInjection::canRemoveMember(const NamedDecl *ND) {
  if (isa<IndirectFieldDecl, UsingShadowDecl, BaseUsingDecl, UsingPackDecl>(
          ND))
    return false;
  if (const auto *FD = dyn_cast<FieldDecl>(ND);
      FD && FD->isAnonymousStructOrUnion())
    return false;
  if (const auto *RD = dyn_cast<CXXRecordDecl>(ND);
      RD && RD->isAnonymousStructOrUnion())
    return false;
  return !ND->isImplicit();
}

void SemaTokenInjection::removeMemberOfOpenClass(NamedDecl *ND) {
  auto *RD = cast<CXXRecordDecl>(ND->getLexicalDeclContext());
  assert(RD->isBeingDefined() && !RD->isLambda() &&
         !RD->isDependentContext() && canRemoveMember(ND) &&
         "members are removed from an open class");
  Sema &S = SemaRef;
  bool KeepAbstract = hasExplicitAbstract(RD);

  // Unqualified lookup inside the member specification goes through the
  // class Scope and the IdResolver; qualified lookup goes through the
  // StoredDeclsMap, which DeclContext::removeDecl updates.
  for (Scope *Sc = S.getCurScope(); Sc; Sc = Sc->getParent()) {
    if (Sc->isDeclScope(ND)) {
      Sc->RemoveDecl(ND);
      S.IdResolver.RemoveDecl(ND);
      break;
    }
  }
  // ActOnFields at the closing brace lays out the fields of the
  // FieldCollector.
  if (auto *FD = dyn_cast<FieldDecl>(ND); FD && S.FieldCollector) {
    bool Removed = S.FieldCollector->RemoveFromCurrent(FD);
    assert(Removed && "fields are removed from the innermost open class");
    (void)Removed;
  }
  S.UnusedPrivateFields.remove(ND);
  RD->removeDecl(ND);

  // The parser skips the late-parsed parts of the member, and of the members
  // of a removed nested class.
  RemovedMembers.insert(ND);
  if (auto *TD = dyn_cast<TemplateDecl>(ND))
    if (NamedDecl *Pattern = TD->getTemplatedDecl())
      RemovedMembers.insert(Pattern);

  RD->recomputeDefinitionData(KeepAbstract);
}

bool SemaTokenInjection::isRemovedMemberSlow(const Decl *D) const {
  while (D) {
    if (RemovedMembers.contains(D))
      return true;
    const auto *Parent =
        dyn_cast_or_null<CXXRecordDecl>(D->getLexicalDeclContext());
    D = Parent;
  }
  return false;
}

// __builtin_ti_test_generic3(mode, arg) edits the class whose member
// specification contains the call (not a template), when the call is
// checked:
// - mode 0, arg "name": removes the members named name ("~X" is the
//   destructor and "X" the constructors of the class X);
// - mode 1, arg (B *)0: adds B as a base, with the access of a base-specifier
//   without access-specifier;
// - mode 2, arg (B *)0: the same, as a virtual base.
// The call is replaced by 1.
ExprResult
SemaTokenInjection::CheckClassMutationTestBuiltinCall(CallExpr *TheCall) {
  Sema &S = SemaRef;
  ASTContext &Ctx = getASTContext();
  SourceLocation Loc = TheCall->getBeginLoc();
  auto Fail = [&](const Twine &Message) {
    Diag(Loc, diag::err_ti_test_hook_failed) << Message.str();
    return ExprError();
  };

  auto *RD = dyn_cast<CXXRecordDecl>(S.CurContext);
  if (!RD || !RD->isBeingDefined() || RD->isLambda() ||
      RD->isDependentContext() || S.inTemplateInstantiation())
    return Fail("the class mutation hook must be used in the member "
                "specification of a class that is not a template");
  if (TheCall->getNumArgs() != 2)
    return Fail("wrong number of arguments");
  std::optional<llvm::APSInt> Mode =
      TheCall->getArg(0)->getIntegerConstantExpr(Ctx);
  if (!Mode || Mode->isNegative() || Mode->getZExtValue() > 2)
    return Fail("unknown mode");
  const Expr *Arg = TheCall->getArg(1);

  if (Mode->isZero()) {
    const auto *SL = dyn_cast<StringLiteral>(Arg->IgnoreParenImpCasts());
    if (!SL || !SL->isOrdinary())
      return Fail("the member name must be a string literal");
    StringRef Name = SL->getString();
    bool Destructor = Name.consume_front("~");
    IdentifierInfo *II = &Ctx.Idents.get(Name);
    DeclarationName DN(II);
    if (II == RD->getIdentifier()) {
      CanQualType T = Ctx.getCanonicalTagType(RD);
      DN = Destructor ? Ctx.DeclarationNames.getCXXDestructorName(T)
                      : Ctx.DeclarationNames.getCXXConstructorName(T);
    } else if (Destructor) {
      return Fail("no member named '" + SL->getString() + "'");
    }

    SmallVector<NamedDecl *, 4> Victims;
    for (NamedDecl *ND : RD->lookup(DN))
      if (ND->getLexicalDeclContext() == RD &&
          (!ND->isImplicit() || isa<IndirectFieldDecl, UsingShadowDecl>(ND)))
        Victims.push_back(ND);
    if (Victims.empty())
      return Fail("no member named '" + SL->getString() + "'");
    for (NamedDecl *ND : Victims)
      if (!canRemoveMember(ND))
        return Fail("cannot remove '" + SL->getString() +
                    "': using-declarations and anonymous members are not "
                    "supported");
    for (NamedDecl *ND : Victims)
      removeMemberOfOpenClass(ND);
  } else {
    QualType BaseType = Arg->getType()->getPointeeType();
    if (BaseType.isNull() || !BaseType->isRecordType())
      return Fail("the base must be given as a pointer to a class");
    TypeSourceInfo *TInfo =
        Ctx.getTrivialTypeSourceInfo(BaseType.getUnqualifiedType(), Loc);
    CXXBaseSpecifier *Base = S.CheckBaseSpecifier(
        RD, SourceRange(Loc, TheCall->getRParenLoc()),
        /*Virtual=*/Mode->getZExtValue() == 2, AS_none, TInfo,
        SourceLocation());
    if (!Base || !addBaseToOpenClass(RD, Base))
      return ExprError();
  }
  return IntegerLiteral::Create(Ctx, llvm::APInt(Ctx.getIntWidth(Ctx.IntTy), 1),
                                Ctx.IntTy, Loc);
}
