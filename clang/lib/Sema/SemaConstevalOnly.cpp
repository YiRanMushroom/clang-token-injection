//===--- SemaConstevalOnly.cpp - P4101 consteval-only values in Sema ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// See SemaConstevalOnly.h. Written for this port; behaviour as the GCC fork
// (gcc/cp/reflect.cc check_out_of_consteval_use, gcc/cp/typeck2.cc
// store_init_value, commit b25c1eb9cc6; no code taken).
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/SemaConstevalOnly.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/ConstevalOnly.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/StmtCXX.h"
#include "clang/Basic/DiagnosticMeta.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Sema/ScopeInfo.h"
#include "llvm/ADT/SetVector.h"
#include "llvm/ADT/SmallString.h"

using namespace clang;

/// Whether the expressions of the context \p Rec are evaluated at run time:
/// not unevaluated, not constant-evaluated and not an immediate function
/// context. An array bound is constant-evaluated even though it evaluates its
/// immediate invocations itself (it may turn out to be the bound of a VLA).
static bool isRuntimeEvaluatedContext(
    const Sema::ExpressionEvaluationContextRecord &Rec) {
  return !Rec.isUnevaluated() && !Rec.isConstantEvaluated() &&
         !Rec.isImmediateFunctionContext();
}

bool clang::tracksImmediateEscalation(const Sema &S) {
  return isRuntimeEvaluatedContext(S.currentEvaluationContext()) &&
         !S.isConstantEvaluatedContext() &&
         !S.isCheckingDefaultArgumentOrInitializer() &&
         !S.RebuildingImmediateInvocation;
}

bool clang::escalatesInContext(
    const Sema &S, const Sema::ExpressionEvaluationContextRecord &Rec) {
  if (!Rec.InImmediateEscalatingFunctionContext)
    return false;
  // In a template instantiation, only a potentially-evaluated expression
  // escalates (C++23 [expr.const]/p16).
  if (!S.inTemplateInstantiation())
    return true;
  return Rec.Context ==
             Sema::ExpressionEvaluationContext::PotentiallyEvaluated ||
         Rec.Context ==
             Sema::ExpressionEvaluationContext::PotentiallyEvaluatedIfUsed;
}

/// The variable or template parameter object that a leaf names, if any.
static const ValueDecl *namedEntity(const Expr *E) {
  if (const auto *DRE = dyn_cast<DeclRefExpr>(E))
    return DRE->getDecl();
  if (const auto *ME = dyn_cast<MemberExpr>(E))
    return dyn_cast<VarDecl>(ME->getMemberDecl());
  return nullptr;
}

bool clang::isConstevalOnlyLeaf(const ASTContext &Ctx, const Expr *E) {
  if (E->isValueDependent() || E->isTypeDependent())
    return false;
  // ^^x is never the null reflection.
  if (isa<CXXReflectExpr>(E))
    return true;
  if (const auto *CE = dyn_cast<ConstantExpr>(E)) {
    if (!CE->hasAPValueResult())
      return false;
    return hasConstevalOnlyConstituent(Ctx, CE->getAPValueResult(),
                                       CE->getType());
  }
  if (const ValueDecl *D = namedEntity(E)) {
    if (const auto *VD = dyn_cast<VarDecl>(D))
      return isImmediateVariable(Ctx, VD);
    if (const auto *TPO = dyn_cast<TemplateParamObjectDecl>(D))
      return hasConstevalOnlyConstituent(Ctx, TPO->getValue(),
                                         TPO->getType());
  }
  return false;
}

/// The expression whose object \p E designates a subobject of: \p E with
/// class member access (.), array subscripts and no-op, derived-to-base and
/// lvalue-to-rvalue conversions stripped.
static const Expr *subobjectRoot(const Expr *E) {
  while (true) {
    E = E->IgnoreParens();
    if (const auto *ICE = dyn_cast<ImplicitCastExpr>(E)) {
      switch (ICE->getCastKind()) {
      case CK_LValueToRValue:
      case CK_NoOp:
      case CK_DerivedToBase:
      case CK_UncheckedDerivedToBase:
      case CK_ArrayToPointerDecay:
        E = ICE->getSubExpr();
        continue;
      default:
        return E;
      }
    }
    if (const auto *ME = dyn_cast<MemberExpr>(E);
        ME && !ME->isArrow() && isa<FieldDecl>(ME->getMemberDecl())) {
      E = ME->getBase();
      continue;
    }
    if (const auto *ASE = dyn_cast<ArraySubscriptExpr>(E)) {
      E = ASE->getBase();
      continue;
    }
    // A template parameter of class type names its template parameter
    // object: X.f for template <S X> (recon/spec/behavior.md 6).
    if (const auto *SNT = dyn_cast<SubstNonTypeTemplateParmExpr>(E)) {
      E = SNT->getReplacement();
      continue;
    }
    return E;
  }
}

/// Whether \p E reads a subobject of an immediate object (an immediate
/// variable, a template parameter object) whose value is not consteval-only:
/// `h.n` for `constexpr H h{plus1, 1}` is a constant, not a consteval-only
/// leaf (GCC 9b278db6e55, g++.dg/reflect/consteval-only-fnptr1.C).
static bool readsNonConstevalOnlySubobject(const ASTContext &Ctx,
                                           const ImplicitCastExpr *E) {
  if (E->getCastKind() != CK_LValueToRValue ||
      !isConstevalOnlyLeaf(Ctx, subobjectRoot(E->getSubExpr())))
    return false;
  Expr::EvalResult R;
  return E->EvaluateAsRValue(R, Ctx, /*InConstantContext=*/true) &&
         !hasConstevalOnlyConstituent(Ctx, R.Val, E->getType());
}

FunctionDecl *clang::getConstevalOnlyCallee(const ASTContext &Ctx,
                                            const CallExpr *Call) {
  if (!Ctx.getLangOpts().Reflection || Call->isValueDependent())
    return nullptr;
  if (const FunctionDecl *D = Call->getDirectCallee()) {
    // A template argument that holds an immediate function: F(1) in an
    // instantiation is a call of it (recon/spec/behavior.md 6).
    // (IgnoreParenImpCasts would also skip the substitution itself.)
    if (!D->isImmediateFunction())
      return nullptr;
    for (const Expr *E = Call->getCallee();;) {
      if (isa<SubstNonTypeTemplateParmExpr>(E))
        return const_cast<FunctionDecl *>(D);
      if (const auto *PE = dyn_cast<ParenExpr>(E))
        E = PE->getSubExpr();
      else if (const auto *BO = dyn_cast<BinaryOperator>(E);
               BO && BO->isPtrMemOp())
        E = BO->getRHS();
      else if (const auto *CE = dyn_cast<ImplicitCastExpr>(E))
        E = CE->getSubExpr();
      else
        return nullptr;
    }
  }
  const Expr *Callee = Call->getCallee()->IgnoreParens();
  // A call through a pointer to member function: its value is the operand
  // on the right of .* or ->*.
  if (const auto *BO = dyn_cast<BinaryOperator>(Callee);
      BO && BO->isPtrMemOp())
    Callee = BO->getRHS();
  if (Callee->isValueDependent() ||
      !isConstevalOnlyLeaf(Ctx, subobjectRoot(Callee)))
    return nullptr;
  Expr::EvalResult R;
  if (!Callee->EvaluateAsRValue(R, Ctx, /*InConstantContext=*/true))
    return nullptr;
  const ValueDecl *D = nullptr;
  if (R.Val.isLValue())
    D = R.Val.getLValueBase().dyn_cast<const ValueDecl *>();
  else if (R.Val.isMemberPointer())
    D = R.Val.getMemberPointerDecl();
  auto *FD = const_cast<FunctionDecl *>(dyn_cast_if_present<FunctionDecl>(D));
  return FD && FD->isImmediateFunction() ? FD : nullptr;
}

namespace {

/// The walk over an expression (or, for the escalation reason, a function
/// body) that finds the consteval-only leaves outside nested immediate
/// function contexts, immediate invocations and unevaluated operands.
class LeafFinder {
  const ASTContext &Ctx;
  SmallVectorImpl<Expr *> &Leaves;
  bool FirstOnly;

public:
  LeafFinder(const ASTContext &Ctx, SmallVectorImpl<Expr *> &Leaves,
             bool FirstOnly)
      : Ctx(Ctx), Leaves(Leaves), FirstOnly(FirstOnly) {}

  bool done() const { return FirstOnly && !Leaves.empty(); }

  void expr(Stmt *S) {
    if (!S || done())
      return;
    // A constant read of a subobject that is not consteval-only.
    if (auto *ICE = dyn_cast<ImplicitCastExpr>(S);
        ICE && readsNonConstevalOnlySubobject(Ctx, ICE))
      return;
    if (auto *E = dyn_cast<Expr>(S); E && isConstevalOnlyLeaf(Ctx, E)) {
      Leaves.push_back(E);
      return;
    }
    switch (S->getStmtClass()) {
    // A constant: manifestly constant-evaluated; an immediate invocation is
    // checked by its value when it is evaluated.
    case Stmt::ConstantExprClass:
    // Unevaluated operands.
    case Stmt::UnaryExprOrTypeTraitExprClass:
    case Stmt::CXXNoexceptExprClass:
    case Stmt::RequiresExprClass:
    case Stmt::ConceptSpecializationExprClass:
    case Stmt::CXXUuidofExprClass:
      return;
    // A statement expression is part of the enclosing full-expression (its
    // own full-expressions are not checked on their own: checkLeavesOf).
    case Stmt::StmtExprClass:
      stmt(cast<StmtExpr>(S)->getSubStmt());
      return;
    // A function of its own, checked where it ends.
    case Stmt::BlockExprClass:
    // Seen where its source expression is.
    case Stmt::OpaqueValueExprClass:
      return;
    case Stmt::CXXTypeidExprClass:
      if (!cast<CXXTypeidExpr>(S)->isPotentiallyEvaluated())
        return;
      break;
    case Stmt::LambdaExprClass:
      for (Expr *Init : cast<LambdaExpr>(S)->capture_inits())
        expr(Init);
      return;
    case Stmt::CXXDefaultArgExprClass:
      expr(cast<CXXDefaultArgExpr>(S)->getExpr());
      return;
    case Stmt::CXXDefaultInitExprClass:
      expr(cast<CXXDefaultInitExpr>(S)->getExpr());
      return;
    case Stmt::DeclRefExprClass:
      // A structured binding designates (part of) its decomposed variable.
      if (auto *BD = dyn_cast<BindingDecl>(cast<DeclRefExpr>(S)->getDecl()))
        expr(BD->getBinding());
      return;
    default:
      break;
    }
    for (Stmt *Child : S->children())
      expr(Child);
  }

  /// A statement of a function body (for the escalation reason).
  void stmt(Stmt *S) {
    if (!S || done())
      return;
    if (isa<Expr>(S))
      return expr(S);
    if (auto *DS = dyn_cast<DeclStmt>(S)) {
      for (Decl *D : DS->decls())
        if (auto *VD = dyn_cast<VarDecl>(D); VD && VD->hasInit() &&
                                             !isManifestlyConstant(VD))
          expr(VD->getInit());
      return;
    }
    if (auto *If = dyn_cast<IfStmt>(S)) {
      if (If->isConsteval())
        return stmt(If->isNegatedConsteval() ? If->getThen() : If->getElse());
      // Only the substatement that is not discarded (both of them while the
      // condition is value-dependent).
      if (If->isConstexpr()) {
        stmt(If->getInit());
        if (std::optional<Stmt *> Case = If->getNondiscardedCase(Ctx))
          return stmt(*Case);
        stmt(If->getThen());
        stmt(If->getElse());
        return;
      }
    }
    for (Stmt *Child : S->children())
      stmt(Child);
  }

private:
  bool isManifestlyConstant(const VarDecl *VD) const {
    return VD->isConstexpr() || VD->isUsableInConstantExpressions(Ctx) ||
           VD->hasConstantInitialization();
  }
};

} // namespace

/// Notes the consteval-only constituent \p C at \p Loc.
static void noteConstituent(Sema &S, SourceLocation Loc,
                            const ConstevalOnlyConstituent &C) {
  // A temporary (an immediate object without a declaration) has no name to
  // print.
  if (C.Kind != ConstevalOnlyKind::Reflection && !C.Entity)
    return;
  SmallString<64> PathStr;
  llvm::raw_svector_ostream OS(PathStr);
  printConstevalOnlyPath(OS, C.Path);
  auto DB = S.Diag(Loc, diag::note_consteval_only_constituent)
            << static_cast<unsigned>(C.Kind);
  if (C.Entity)
    DB << C.Entity;
  else
    DB << "";
  DB << !C.Path.empty() << PathStr;
}

/// Notes what makes the leaf \p E consteval-only (nothing for ^^x).
static void noteLeaf(Sema &S, const Expr *E) {
  const ASTContext &Ctx = S.getASTContext();
  if (const ValueDecl *D = namedEntity(E); D && isa<VarDecl>(D)) {
    S.Diag(D->getLocation(), diag::note_consteval_only_immediate_variable)
        << D;
    return;
  }
  const APValue *V = nullptr;
  APValue Storage;
  QualType T = E->getType();
  if (const auto *CE = dyn_cast<ConstantExpr>(E)) {
    Storage = CE->getAPValueResult();
    V = &Storage;
  } else if (const ValueDecl *D = namedEntity(E)) {
    if (const auto *TPO = dyn_cast<TemplateParamObjectDecl>(D)) {
      V = &TPO->getValue();
      T = TPO->getType();
    }
  }
  if (!V)
    return;
  SmallVector<ConstevalOnlyPathEntry, 8> Path;
  std::optional<ConstevalOnlyConstituent> C =
      findConstevalOnlyConstituent(Ctx, *V, T, Path);
  if (C)
    noteConstituent(S, E->getExprLoc(), *C);
}

/// Resolves the leaves \p Leaves of one full-expression, or of one variable
/// initializer, in the context \p Rec.
static void resolveLeaves(Sema &S,
                          const Sema::ExpressionEvaluationContextRecord &Rec,
                          SmallVectorImpl<Expr *> &Leaves) {
  if (Leaves.empty())
    return;
  const auto *VarInit =
      Rec.ExprContext ==
              Sema::ExpressionEvaluationContextRecord::EK_VariableInit
          ? dyn_cast_or_null<VarDecl>(Rec.ManglingContextDecl)
          : nullptr;
  // The initializer of a constexpr variable is manifestly constant-evaluated
  // even when it is not a constant expression (that error is reported
  // already).
  if (VarInit && VarInit->isConstexpr())
    return;
  SourceManager &SM = S.getSourceManager();
  llvm::stable_sort(Leaves, [&](const Expr *A, const Expr *B) {
    return SM.isBeforeInTranslationUnit(A->getBeginLoc(), B->getBeginLoc());
  });

  // An expression of a discarded statement is never evaluated: it neither
  // escalates nor is ill-formed, but a variable declared there is (GCC).
  bool Discarded = Rec.isDiscardedStatementContext();
  if (!Discarded && escalatesInContext(S, Rec)) {
    // The reason is found again by noteConstevalOnlyEscalationReason.
    S.MarkExpressionAsImmediateEscalating(Leaves.front());
    return;
  }

  // GCC: one error per variable, one per leaf elsewhere.
  if (VarInit) {
    S.Diag(VarInit->getLocation(), diag::err_consteval_only_value_in_variable)
        << VarInit << Leaves.front()->getSourceRange();
    noteLeaf(S, Leaves.front());
    return;
  }
  if (Discarded)
    return;
  for (Expr *E : Leaves) {
    S.Diag(E->getExprLoc(),
           diag::err_consteval_only_value_outside_immediate_context)
        << E->getSourceRange();
    noteLeaf(S, E);
  }
}

/// Collects the leaves of \p E (an expression of the current context) and
/// resolves them, or keeps them in a variable initializer.
static void checkLeavesOf(Sema &S, Expr *E) {
  if (!E || !S.getLangOpts().Reflection || !tracksImmediateEscalation(S) ||
      S.CurContext->isDependentContext() || E->isInstantiationDependent())
    return;
  // A full-expression within a statement expression is part of the full-
  // expression that contains the statement expression, which checks it.
  if (sema::FunctionScopeInfo *FSI = S.getCurFunction();
      FSI && !FSI->CompoundScopes.empty() && S.getCurCompoundScope().IsStmtExpr)
    return;
  SmallVector<Expr *, 4> Leaves;
  LeafFinder(S.getASTContext(), Leaves, /*FirstOnly=*/false).expr(E);
  if (Leaves.empty())
    return;
  Sema::ExpressionEvaluationContextRecord &Rec = S.currentEvaluationContext();
  if (Rec.ExprContext ==
      Sema::ExpressionEvaluationContextRecord::EK_VariableInit) {
    // Whether the initializer is manifestly constant-evaluated (an immediate
    // function context) is known when the context ends.
    Rec.ConstevalOnlyLeaves.insert(Leaves.begin(), Leaves.end());
    return;
  }
  resolveLeaves(S, Rec, Leaves);
}

void clang::checkConstevalOnlyFullExpr(Sema &S, Expr *FE) {
  checkLeavesOf(S, FE);
}

void clang::resolveConstevalOnlyLeaves(
    Sema &S, Sema::ExpressionEvaluationContextRecord &Rec,
    ArrayRef<ConstantExpr *> Evaluated) {
  llvm::SmallSetVector<Expr *, 4> Leaves;
  Leaves.insert(Rec.ConstevalOnlyLeaves.begin(),
                Rec.ConstevalOnlyLeaves.end());
  for (ConstantExpr *CE : Evaluated)
    if (isConstevalOnlyLeaf(S.getASTContext(), CE))
      Leaves.insert(CE);
  if (Leaves.empty())
    return;
  // A default member initializer or default argument rebuilt where it is used
  // has a context of its own but is part of the enclosing full-expression
  // (an aggregate initialization, a call): the enclosing context decides.
  if (isa_and_present<FieldDecl, ParmVarDecl>(Rec.ManglingContextDecl) &&
      S.ExprEvalContexts.size() >= 2 && &S.ExprEvalContexts.back() == &Rec) {
    S.ExprEvalContexts[S.ExprEvalContexts.size() - 2]
        .ConstevalOnlyLeaves.insert(Leaves.begin(), Leaves.end());
    return;
  }
  // As for the leaves found directly (checkLeavesOf): nothing to resolve in a
  // context that is not evaluated at run time, also for the immediate
  // invocations it evaluated (an array bound).
  if (!isRuntimeEvaluatedContext(Rec))
    return;
  SmallVector<Expr *, 4> Sorted(Leaves.begin(), Leaves.end());
  resolveLeaves(S, Rec, Sorted);
}

void clang::checkConstevalOnlyVariable(Sema &S, VarDecl *VD) {
  if (!S.getLangOpts().Reflection || VD->isConstexpr())
    return;
  const APValue *V = VD->getEvaluatedValue();
  if (!V)
    return;
  SmallVector<ConstevalOnlyPathEntry, 8> Path;
  std::optional<ConstevalOnlyConstituent> C =
      findConstevalOnlyConstituent(S.getASTContext(), *V, VD->getType(), Path);
  if (!C)
    return;
  // As for a leaf, but in the context of the declaration, not of its
  // initializer (a constinit initializer is manifestly constant-evaluated,
  // hence an immediate function context, and the variable is still not
  // constexpr): a local of an immediate function is fine, one of an
  // immediate-escalating function makes it escalate (GCC: a local of a
  // consteval function or of a lambda is fine, one of a constexpr function
  // is not).
  if (const auto *FD =
          dyn_cast_or_null<FunctionDecl>(VD->getParentFunctionOrMethod())) {
    if (FD->isImmediateFunction())
      return;
    if (FD->isImmediateEscalating()) {
      if (sema::FunctionScopeInfo *FSI = S.getCurFunction())
        FSI->FoundImmediateEscalatingExpression = true;
      return;
    }
  }
  const Expr *Init = VD->getInit();
  S.Diag(VD->getLocation(), diag::err_consteval_only_value_in_variable)
      << VD << (Init ? Init->getSourceRange() : SourceRange());
  noteConstituent(S, Init ? Init->getExprLoc() : VD->getLocation(), *C);
}

bool clang::noteConstevalOnlyEscalationReason(Sema &S,
                                              const FunctionDecl *FD) {
  if (!S.getLangOpts().Reflection)
    return false;
  SmallVector<Expr *, 1> Leaves;
  LeafFinder Finder(S.getASTContext(), Leaves, /*FirstOnly=*/true);
  const CXXCtorInitializer *InInit = nullptr;
  const auto *Ctor = dyn_cast<CXXConstructorDecl>(FD);
  if (Ctor) {
    for (const CXXCtorInitializer *Init : Ctor->inits()) {
      Finder.expr(Init->getInit());
      if (Finder.done()) {
        InInit = Init;
        break;
      }
    }
  }
  if (!Finder.done())
    Finder.stmt(FD->getBody());
  if (!Finder.done())
    return false;
  const FieldDecl *Field = InInit ? InInit->getAnyMember() : nullptr;
  S.Diag(InInit && !InInit->isWritten() ? Ctor->getLocation()
                                         : Leaves.front()->getExprLoc(),
         diag::note_immediate_function_reason_consteval_only)
      << FD << (Ctor != nullptr) << (Field != nullptr)
      << (InInit && !InInit->isWritten()) << Field;
  return true;
}
