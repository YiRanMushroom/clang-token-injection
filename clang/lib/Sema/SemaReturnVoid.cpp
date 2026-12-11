//===--- SemaReturnVoid.cpp - operator return_void ------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// recon/spec/behavior.md 16c: 'static T operator return_void();' in class T
// is the value of a function returning T that returns none: falling off the
// end and 'return;' mean 'return T::operator return_void();'. The same call
// is the missing arm of a valued if or switch (16a) and the value of a
// coroutine's 'co_return;' when the promise has only return_value
// (SemaBlockExpr.cpp, SemaCoroutine.cpp).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/StmtCXX.h"
#include "clang/Sema/AnalysisBasedWarnings.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"

using namespace clang;

CXXMethodDecl *SemaTokenInjection::findReturnVoidOperator(QualType T,
                                                         SourceLocation Loc) {
  if (!getLangOpts().TokenInjection || T.isNull() || T->isDependentType())
    return nullptr;
  auto *RD = T->getAsCXXRecordDecl();
  if (!RD || !SemaRef.isCompleteType(Loc, T))
    return nullptr;
  ASTContext &Ctx = getASTContext();
  LookupResult R(SemaRef,
                 Ctx.DeclarationNames.getCXXOperatorName(OO_ReturnVoid), Loc,
                 Sema::LookupOrdinaryName);
  R.suppressDiagnostics();
  if (!SemaRef.LookupQualifiedName(R, RD) || R.isAmbiguous())
    return nullptr;
  // A base's operator counts only if it returns T.
  for (NamedDecl *D : R)
    if (auto *MD = dyn_cast<CXXMethodDecl>(D->getUnderlyingDecl()))
      if (MD->isStatic() && !MD->getNumParams() &&
          Ctx.hasSameUnqualifiedType(MD->getReturnType(), T))
        return MD;
  return nullptr;
}

ExprResult SemaTokenInjection::buildReturnVoidCall(QualType T,
                                                   SourceLocation Loc) {
  CXXMethodDecl *MD = findReturnVoidOperator(T, Loc);
  if (!MD)
    return ExprEmpty();
  // Access is checked here, at the use, as for T::operator return_void.
  if (getLangOpts().AccessControl) {
    LookupResult R(SemaRef, MD->getDeclName(), Loc, Sema::LookupOrdinaryName);
    SemaRef.LookupQualifiedName(R, T->getAsCXXRecordDecl());
    LookupResult::Filter F = R.makeFilter();
    while (F.hasNext())
      if (F.next()->getUnderlyingDecl() != MD)
        F.erase();
    F.done();
    SemaRef.CheckLookupAccess(R);
    R.suppressDiagnostics();
  }
  if (SemaRef.DiagnoseUseOfDecl(MD, Loc))
    return ExprError();
  Expr *Ref = SemaRef.BuildDeclRefExpr(MD, MD->getType(), VK_LValue, Loc);
  return SemaRef.BuildCallExpr(nullptr, Ref, Loc, {}, Loc);
}

void SemaTokenInjection::finishVoidReturns(
    FunctionDecl *FD, SmallVectorImpl<ReturnStmt *> &VoidReturns) {
  for (ReturnStmt *RS : VoidReturns) {
    QualType RT = FD->getReturnType();
    if (!RT->isUndeducedType()) {
      ExprResult V = buildReturnVoidCall(RT, RS->getReturnLoc());
      if (V.isUsable())
        V = SemaRef.PerformCopyInitialization(
            InitializedEntity::InitializeResult(RS->getReturnLoc(), RT),
            RS->getReturnLoc(),
            V.get());
      if (V.isUsable())
        V = SemaRef.ActOnFinishFullExpr(V.get(), RS->getReturnLoc(),
                                        /*DiscardedValue=*/false);
      if (V.isInvalid()) {
        FD->setInvalidDecl();
        continue;
      }
      if (V.isUsable()) {
        RS->setRetValue(V.get());
        continue;
      }
    }
    // As usual: 'return;' deduces void.
    if (const AutoType *AT = RT->getContainedAutoType())
      if (SemaRef.DeduceFunctionTypeFromReturnExpr(FD, RS->getReturnLoc(),
                                                   nullptr, AT))
        FD->setInvalidDecl();
  }
  VoidReturns.clear();
}

Stmt *SemaTokenInjection::returnVoidAtEnd(FunctionDecl *FD, Stmt *Body,
                                          bool IsCoroutine, bool HadErrors) {
  auto *CS = dyn_cast_or_null<CompoundStmt>(Body);
  // After an error in the body (a statement dropped), the end may only seem
  // reachable.
  if (!CS || IsCoroutine || HadErrors || FD->isInvalidDecl() ||
      FD->isDependentContext())
    return Body;
  QualType RT = FD->getReturnType();
  if (RT->isUndeducedType() || !findReturnVoidOperator(RT, CS->getRBracLoc()))
    return Body;
  if (!sema::mayFallOffEnd(SemaRef, FD))
    return Body;
  // An inaccessible or deleted operator is an error here, at the end that
  // can be reached.
  StmtResult Ret = SemaRef.BuildReturnStmt(CS->getRBracLoc(), nullptr);
  if (Ret.isInvalid()) {
    FD->setInvalidDecl();
    return Body;
  }
  SmallVector<Stmt *, 16> Stmts(CS->body());
  Stmts.push_back(Ret.get());
  Stmt *NewBody = CompoundStmt::Create(
      getASTContext(), Stmts,
      CS->hasStoredFPFeatures() ? CS->getStoredFPFeatures()
                                : FPOptionsOverride(),
      CS->getLBracLoc(), CS->getRBracLoc());
  FD->setBody(NewBody);
  return NewBody;
}
