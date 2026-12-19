//===--- StmtTokenInjection.cpp - Token injection AST nodes ---------------===//
//
// Copyright 2026 Jump Trading LLC
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The AST nodes of token injection: the injected tokens a template keeps
// until it is instantiated (InjectedTokensStmt, InjectedTokensExpr), token
// sequence literals (CXXTokenSequenceExpr), and the stand-ins of kept bodies
// and members.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/StmtTokenInjection.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/DependenceFlags.h"
#include "clang/AST/TokenInjectionStandIn.h"
#include "clang/Basic/SourceManager.h"

using namespace clang;

//===----------------------------------------------------------------------===//
// InjectedTokensStmt
//===----------------------------------------------------------------------===//

InjectedTokensStmt *InjectedTokensStmt::Create(
    const ASTContext &C, InjectedTokensForm Form, SourceRange Range,
    DeclContext *Context, Stmt *Generator, const TokenSequence *Tokens,
    ArrayRef<InjectedTokensBinding> Bindings,
    ArrayRef<InjectedTokensFrame> Frames, uint64_t LookupMark) {
#ifndef NDEBUG
  unsigned Owned = 0;
  for (const InjectedTokensFrame &F : Frames)
    Owned += F.NumBindings;
  assert(Owned == Bindings.size() && "frames do not own exactly the bindings");
#endif
  void *Mem = C.Allocate(
      totalSizeToAlloc<InjectedTokensBinding, InjectedTokensFrame>(
          Bindings.size(), Frames.size()),
      alignof(InjectedTokensStmt));
  auto *S = new (Mem) InjectedTokensStmt(Bindings.size(), Frames.size());
  S->Form = Form;
  S->Range = Range;
  S->Context = Context;
  S->Generator = Generator;
  S->Tokens = Tokens ? Tokens : TokenSequence::createEmpty(C);
  S->LookupMark = LookupMark;
  llvm::copy(Bindings, S->getTrailingObjects<InjectedTokensBinding>());
  llvm::copy(Frames, S->getTrailingObjects<InjectedTokensFrame>());
  return S;
}

InjectedTokensStmt *InjectedTokensStmt::CreateEmpty(const ASTContext &C,
                                                    unsigned NumBindings,
                                                    unsigned NumFrames) {
  void *Mem = C.Allocate(
      totalSizeToAlloc<InjectedTokensBinding, InjectedTokensFrame>(NumBindings,
                                                                   NumFrames),
      alignof(InjectedTokensStmt));
  return new (Mem) InjectedTokensStmt(NumBindings, NumFrames);
}

StringRef InjectedTokensStmt::getFormName(InjectedTokensForm F) {
  switch (F) {
  case InjectedTokensForm::Statements:
    return "statements";
  case InjectedTokensForm::Members:
    return "members";
  case InjectedTokensForm::NamespaceDecls:
    return "namespace";
  case InjectedTokensForm::Expression:
    return "expression";
  case InjectedTokensForm::FunctionBody:
    return "body";
  case InjectedTokensForm::Declaration:
    return "declaration";
  }

  llvm_unreachable("unknown injected tokens form");
}

StringRef
InjectedTokensStmt::getBindingKindName(InjectedTokensBindingKind K) {
  switch (K) {
  case InjectedTokensBindingKind::TemplateParameter:
    return "template-parameter";
  case InjectedTokensBindingKind::Local:
    return "local";
  case InjectedTokensBindingKind::StructuredBinding:
    return "structured-binding";
  }
  llvm_unreachable("unknown injected tokens binding kind");
}

//===----------------------------------------------------------------------===//
// InjectedTokensExpr
//===----------------------------------------------------------------------===//

InjectedTokensExpr *InjectedTokensExpr::Create(const ASTContext &C,
                                               InjectedTokensStmt *Placeholder,
                                               ArrayRef<Expr *> Operands,
                                               const InjectedTokensCall &Call) {
  assert(Placeholder->getForm() == InjectedTokensForm::Expression &&
         "the placeholder of an expression");
  void *Mem = C.Allocate(totalSizeToAlloc<Stmt *>(1 + Operands.size()),
                         alignof(InjectedTokensExpr));
  auto *E = new (Mem) InjectedTokensExpr(C.DependentTy, Operands.size());
  E->Call = Call;
  Stmt **Children = E->getTrailingObjects();
  Children[0] = Placeholder;
  ExprDependence D = ExprDependence::TypeValueInstantiation;
  for (unsigned I = 0; I != Operands.size(); ++I) {
    Children[1 + I] = Operands[I];
    D |= Operands[I]->getDependence();
  }
  E->setDependence(D);
  return E;
}

InjectedTokensExpr *InjectedTokensExpr::CreateEmpty(const ASTContext &C,
                                                    unsigned NumOperands) {
  void *Mem = C.Allocate(totalSizeToAlloc<Stmt *>(1 + NumOperands),
                         alignof(InjectedTokensExpr));
  return new (Mem) InjectedTokensExpr(EmptyShell(), NumOperands);
}

//===----------------------------------------------------------------------===//
// CXXTokenSequenceExpr
//===----------------------------------------------------------------------===//

// Adapted from brevzin/llvm-project, branch compiler-explorer/barry, commit
// 954c3daea842, clang/lib/AST/ExprCXX.cpp:1993-2069 (Create, CreateEmpty) and
// clang/lib/AST/ComputeDependence.cpp:1054-1066 (the dependence of the
// interpolations).
CXXTokenSequenceExpr *CXXTokenSequenceExpr::Create(
    const ASTContext &C, QualType Ty, SourceLocation OperatorLoc,
    SourceRange BraceRange, const TokenSequence *Tokens,
    ArrayRef<Expr *> Interpolations) {
  if (!Tokens)
    Tokens = TokenSequence::createEmpty(C);
  // Without interpolations, the node is the raw part of a lowered literal
  // (SemaTokenSequence.cpp): the pieces for its slots are elsewhere.
  assert((Interpolations.empty() ||
          llvm::count_if(Tokens->tokens(), isInterpolationSlot) ==
              (long)Interpolations.size()) &&
         "slot tokens do not match the interpolations");
  void *Mem = C.Allocate(totalSizeToAlloc<Stmt *>(Interpolations.size()),
                         alignof(CXXTokenSequenceExpr));
  auto *E = new (Mem) CXXTokenSequenceExpr(Ty, Interpolations.size());
  E->Tokens = Tokens;
  E->OperatorLoc = OperatorLoc;
  E->BraceRange = BraceRange;
  ExprDependence D = ExprDependence::None;
  Stmt **Children = E->getTrailingObjects();
  for (unsigned I = 0; I != Interpolations.size(); ++I) {
    Children[I] = Interpolations[I];
    if (Interpolations[I])
      D |= Interpolations[I]->getDependence();
  }
  E->setDependence(D);
  return E;
}

CXXTokenSequenceExpr *
CXXTokenSequenceExpr::CreateEmpty(const ASTContext &C,
                                  unsigned NumInterpolations) {
  void *Mem = C.Allocate(totalSizeToAlloc<Stmt *>(NumInterpolations),
                         alignof(CXXTokenSequenceExpr));
  auto *E = new (Mem) CXXTokenSequenceExpr(EmptyShell(), NumInterpolations);
  std::fill_n(E->getTrailingObjects(), NumInterpolations, nullptr);
  return E;
}

Token CXXTokenSequenceExpr::makeInterpolationSlot(SourceLocation Loc) {
  Token T;
  T.startToken();
  T.setKind(tok::annot_primary_expr);
  T.setLocation(Loc);
  T.setAnnotationEndLoc(Loc);
  T.setAnnotationValue(nullptr);
  return T;
}

//===----------------------------------------------------------------------===//
// Stand-ins
//===----------------------------------------------------------------------===//

Stmt *clang::getKeptBodyStandIn(const Stmt *Body) {
  const auto *CS = dyn_cast_or_null<CompoundStmt>(Body);
  if (!CS || CS->size() != 1)
    return nullptr;
  const auto *Kept = dyn_cast<InjectedTokensStmt>(CS->body_front());
  if (!Kept || Kept->getForm() != InjectedTokensForm::FunctionBody ||
      Kept->getGenerator())
    return nullptr;
  const auto *FD = dyn_cast_or_null<FunctionDecl>(Kept->getContext());
  if (!FD)
    return nullptr;
  if (FunctionTemplateDecl *FTD = FD->getDescribedFunctionTemplate()) {
    for (FunctionDecl *Spec : FTD->specializations())
      if (Spec->getTemplateSpecializationKind() != TSK_ExplicitSpecialization)
        if (Stmt *B = Spec->getBody())
          return B;
    return nullptr;
  }
  // A member of a class template: its instantiation in a specialization.
  const auto *MD = dyn_cast<CXXMethodDecl>(FD);
  ClassTemplateDecl *CTD =
      MD ? MD->getParent()->getDescribedClassTemplate() : nullptr;
  if (!CTD)
    return nullptr;
  // (By name: a walk of every member of every specialization is quadratic
  // over the members of a class.)
  for (ClassTemplateSpecializationDecl *Spec : CTD->specializations())
    for (NamedDecl *D : Spec->lookup(FD->getDeclName()))
      if (auto *M = dyn_cast<CXXMethodDecl>(D);
          M && M->getInstantiatedFromMemberFunction() == FD)
        if (Stmt *B = M->getBody())
          return B;
  return nullptr;
}

CXXRecordDecl *clang::getKeptMembersStandIn(const CXXRecordDecl *RD) {
  if (!RD->hasAttr<TIKeptMembersAttr>())
    return nullptr;
  ClassTemplateDecl *CTD = RD->getDescribedClassTemplate();
  if (!CTD)
    return nullptr;
  for (ClassTemplateSpecializationDecl *Spec : CTD->specializations())
    if (Spec->getSpecializationKind() != TSK_ExplicitSpecialization &&
        Spec->isCompleteDefinition())
      return Spec;
  return nullptr;
}

const NamedDecl *clang::getKeptMemberStandIn(const NamedDecl *D) {
  const auto *Spec =
      dyn_cast<ClassTemplateSpecializationDecl>(D->getDeclContext());
  if (!Spec)
    return nullptr;
  const CXXRecordDecl *StandIn =
      getKeptMembersStandIn(Spec->getSpecializedTemplate()->getTemplatedDecl());
  if (!StandIn)
    return nullptr;
  if (StandIn == Spec)
    return D;
  const SourceManager &SM = D->getASTContext().getSourceManager();
  SourceLocation Spelling = SM.getSpellingLoc(D->getLocation());
  for (const NamedDecl *M : StandIn->lookup(D->getDeclName()))
    if (M->getKind() == D->getKind() && !M->isImplicit() &&
        SM.getSpellingLoc(M->getLocation()) == Spelling)
      return M;
  return nullptr;
}

Stmt *clang::getStaticBlockCode(const Decl *D) {
  const auto *A = D->getAttr<TIStaticBlockAttr>();
  if (!A || A->getRunner())
    return nullptr;
  if (const auto *FD = dyn_cast<FunctionDecl>(D))
    return FD->getBody();
  // The variable's initializer is `([] { BLOCK }(), true)`: the lambda's body.
  const auto *VD = dyn_cast<VarDecl>(D);
  llvm::SmallVector<const Stmt *, 8> Work;
  if (VD && VD->getInit())
    Work.push_back(VD->getInit());
  while (!Work.empty()) {
    const Stmt *S = Work.pop_back_val();
    if (const auto *L = dyn_cast<LambdaExpr>(S))
      return L->getBody();
    for (const Stmt *C : S->children())
      if (C)
        Work.push_back(C);
  }
  return nullptr;
}
