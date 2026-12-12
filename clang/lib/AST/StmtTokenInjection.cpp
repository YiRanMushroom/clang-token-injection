//===--- StmtTokenInjection.cpp - Token injection AST nodes ---------------===//
//
// Copyright 2026 Jump Trading LLC
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/AST/StmtTokenInjection.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DependenceFlags.h"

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
  case InjectedTokensForm::OperatorMark:
    return "operator-mark";
  case InjectedTokensForm::Declaration:
    return "declaration";
  }

  llvm_unreachable("unknown injected tokens form");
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
