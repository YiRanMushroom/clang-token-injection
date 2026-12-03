//===--- SemaClassMutation.cpp - Test hook for edits of an open class -----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the test-only builtin __builtin_ti_test_generic3,
// which drives the edits of an open class (SemaOpenEntity: add_base, the
// removal of a member by its own decorator). It follows the phase-0 spike S3
// of this project (branch spike/class-mutation, commit 8134ee660a7e), where a
// test-only pragma drove the same mechanism.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaOpenEntity.h"
#include "clang/Sema/SemaTokenInjection.h"

using namespace clang;

// __builtin_ti_test_generic3(mode, arg) edits the class whose member
// specification contains the call (not a template; a specialization being
// instantiated if the call is dependent), when the call is checked:
// - mode 0, arg "name": removes the members named name ("~X" is the
//   destructor and "X" the constructors of the class X);
// - mode 1, arg (B *)0: adds B as a base, with the access of a base-specifier
//   without access-specifier;
// - mode 2, arg (B *)0: the same, as a virtual base;
// - mode 3, arg 0: reads whether the class is an aggregate, polymorphic and
//   empty so far, and discards the answers: a reader of a prefix of the class
//   for the read tracking (-ftoken-injection-verify-open-reads).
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

  SemaOpenEntity &OE = S.OpenEntity();
  auto *RD = dyn_cast<CXXRecordDecl>(S.CurContext);
  sema::OpenClass *OC = RD ? OE.getOpenClass(RD) : nullptr;
  if (!OC || RD->isDependentContext())
    return Fail("the class mutation hook must be used in the member "
                "specification of a class that is not a template");
  if (TheCall->getNumArgs() != 2)
    return Fail("wrong number of arguments");
  std::optional<llvm::APSInt> Mode =
      TheCall->getArg(0)->getIntegerConstantExpr(Ctx);
  if (!Mode || Mode->isNegative() || Mode->getZExtValue() > 3)
    return Fail("unknown mode");
  const Expr *Arg = TheCall->getArg(1);

  if (Mode->getZExtValue() == 3) {
    (void)RD->isAggregate();
    (void)RD->isPolymorphic();
    (void)RD->isEmpty();
  } else if (Mode->isZero()) {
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
      if (!SemaOpenEntity::canRemoveMember(ND))
        return Fail("cannot remove '" + SL->getString() +
                    "': using-declarations and anonymous members are not "
                    "supported");
    for (NamedDecl *ND : Victims)
      OE.removeMember(*OC, ND);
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
    if (!Base || !OE.addBase(*OC, Base))
      return ExprError();
  }
  return IntegerLiteral::Create(Ctx, llvm::APInt(Ctx.getIntWidth(Ctx.IntTy), 1),
                                Ctx.IntTy, Loc);
}
