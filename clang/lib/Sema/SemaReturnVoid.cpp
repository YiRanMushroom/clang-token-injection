//===--- SemaReturnVoid.cpp - operator return void ------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// recon/spec/behavior.md 16c: 'static T operator return void();' in class T
// is the value of a function returning T that returns none: falling off the
// end and 'return;' mean 'return T::operator return void();'. The same call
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
  // Access is checked here, at the use, as for T::operator return void.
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
  // After an error in the body (a statement dropped), the end may only seem
  // reachable.
  if (!Body || HadErrors || FD->isInvalidDecl() || FD->isDependentContext())
    return Body;
  if (IsCoroutine) {
    if (auto *CB = dyn_cast<CoroutineBodyStmt>(Body))
      diagnoseCoroutineFallOff(FD, CB);
    return Body;
  }
  // The end of a function-try-block is the end of its try block and of
  // each handler.
  auto *CS = dyn_cast<CompoundStmt>(Body);
  auto *Try = dyn_cast<CXXTryStmt>(Body);
  if (!CS && !Try)
    return Body;
  QualType RT = FD->getReturnType();
  if (RT->isUndeducedType() || !findReturnVoidOperator(RT, Body->getEndLoc()))
    return Body;
  if (!sema::mayFallOffEnd(SemaRef, FD))
    return Body;
  // The block with 'return;' at its end. An inaccessible or deleted operator
  // is an error here, at the end that can be reached.
  ASTContext &Ctx = getASTContext();
  auto WithReturn = [&](CompoundStmt *B) -> CompoundStmt * {
    StmtResult Ret = SemaRef.BuildReturnStmt(B->getRBracLoc(), nullptr);
    if (Ret.isInvalid())
      return nullptr;
    SmallVector<Stmt *, 16> Stmts(B->body());
    Stmts.push_back(Ret.get());
    return CompoundStmt::Create(Ctx, Stmts,
                                B->hasStoredFPFeatures()
                                    ? B->getStoredFPFeatures()
                                    : FPOptionsOverride(),
                                B->getLBracLoc(), B->getRBracLoc());
  };
  Stmt *NewBody = nullptr;
  if (CS) {
    NewBody = WithReturn(CS);
  } else if (CompoundStmt *TryBlock = WithReturn(Try->getTryBlock())) {
    SmallVector<Stmt *, 4> Handlers;
    for (unsigned I = 0, N = Try->getNumHandlers(); I != N; ++I) {
      CXXCatchStmt *H = Try->getHandler(I);
      CompoundStmt *Block = WithReturn(cast<CompoundStmt>(H->getHandlerBlock()));
      if (!Block)
        break;
      Handlers.push_back(new (Ctx) CXXCatchStmt(H->getCatchLoc(),
                                                H->getExceptionDecl(), Block));
    }
    if (Handlers.size() == Try->getNumHandlers())
      NewBody = CXXTryStmt::Create(Ctx, Try->getTryLoc(), TryBlock, Handlers);
  }
  if (!NewBody) {
    FD->setInvalidDecl();
    return Body;
  }
  FD->setBody(NewBody);
  return NewBody;
}
