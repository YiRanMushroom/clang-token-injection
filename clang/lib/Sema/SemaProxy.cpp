//=== SemaProxy.cpp - Sema proxy for effectual constant evaluation --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements a proxy to the Sema class that can be provided to the
// constant evaluator, thereby facilitating evaluations capable of acting on and
// querying the AST.
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/SemaProxy.h"
#include "SemaMetaImpl.h"
#include "clang/Sema/MandatedEvaluation.h"
#include "clang/AST/ConstevalProfiler.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/ExprCXX.h"
#include "clang/Sema/EffectJournal.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"

namespace clang {
namespace sema {

EvalProxy::EvalProxy(clang::Sema &SemaRef, InjectionSource Source)
    : SemaRef(SemaRef), Source(Source) {
  if (SemaRef.getLangOpts().TokenInjection)
    EffectFrame = SemaRef.TokenInjection().getEffectJournal().openFrame();
}

EvalProxy::~EvalProxy() {
  if (EffectFrame)
    SemaRef.TokenInjection().getEffectJournal().closeFrame(*EffectFrame,
                                                           CommitEffects);
}

TokenInjectionSema *EvalProxy::getTokenInjectionSema() {
  if (!EffectFrame)
    return nullptr;
  return &SemaRef.TokenInjection().getEffectJournal();
}

MetaSema *EvalProxy::getMetaSema() {
  if (!Meta && SemaRef.getLangOpts().Reflection)
    Meta = std::make_unique<MetaSemaImpl>(SemaRef);
  return Meta.get();
}

/// -fconsteval-profile: what the evaluation is (recon/spec/behavior.md 19).
static std::string profiledWhat(Sema &S, const MandatedEvaluationOptions &Opts,
                                const Expr *E,
                                std::optional<ConstantExprKind> Kind) {
  if (Opts.Source.Block)
    return "consteval block";
  if (Opts.Source.Decorated || Opts.Source.TokenDecoratorPlace) {
    std::string What = "decorator";
    if (const auto *ND = dyn_cast_or_null<NamedDecl>(Opts.Source.Decorated)) {
      llvm::raw_string_ostream OS(What);
      OS << " of ";
      ND->getNameForDiagnostic(OS, S.getPrintingPolicy(), /*Qualified=*/true);
    }
    return What;
  }
  if (Kind == ConstantExprKind::ImmediateInvocation) {
    std::string What = "consteval call";
    const Expr *Call = E;
    if (const auto *CE = dyn_cast_or_null<ConstantExpr>(Call))
      Call = CE->getSubExpr();
    const FunctionDecl *Callee = nullptr;
    if (Call) {
      Call = Call->IgnoreImplicit();
      if (const auto *C = dyn_cast<CallExpr>(Call))
        Callee = C->getDirectCallee();
      else if (const auto *C = dyn_cast<CXXConstructExpr>(Call))
        Callee = C->getConstructor();
    }
    if (Callee) {
      llvm::raw_string_ostream OS(What);
      OS << " ";
      Callee->getNameForDiagnostic(OS, S.getPrintingPolicy(),
                                   /*Qualified=*/true);
    }
    return What;
  }
  if (Kind == ConstantExprKind::ClassTemplateArgument ||
      Kind == ConstantExprKind::NonClassTemplateArgument)
    return "template argument";
  return "constant expression";
}

static MandatedEvaluation evaluateMandatedImpl(
    Sema &S,
    llvm::function_ref<bool(Expr::EvalResult &, SemaProxy &)> Evaluate,
    const MandatedEvaluationOptions &Opts, const Expr *E,
    std::optional<ConstantExprKind> Kind) {
  SourceLocation Loc = Opts.Loc;
  if (Loc.isInvalid()) {
    if (Opts.Source.Block)
      Loc = Opts.Source.Block->getLocation();
    else if (E)
      Loc = E->getBeginLoc();
    else if (Opts.Source.Decorated)
      Loc = Opts.Source.Decorated->getLocation();
  }
  ConstevalProfiler::EvaluationScope Profile(
      S.getASTContext(), [&] { return profiledWhat(S, Opts, E, Kind); }, Loc,
      /*MayInject=*/bool(Opts.Source));
  MandatedEvaluation R;
  Expr::EvalResult Eval;
  Eval.Diag = &R.Notes;
  Eval.ExtendedDiag = Opts.ExtendedNotes;
  EvalProxy SProxy(S, Opts.Source);
  if (Opts.Tried)
    SProxy.setTried();
  R.Evaluated = Evaluate(Eval, SProxy);
  R.Val = std::move(Eval.Val);
  R.HasSideEffects = Eval.HasSideEffects;
  R.HasUndefinedBehavior = Eval.HasUndefinedBehavior;
  R.EffectsKept =
      Opts.KeepEffects && (Opts.Accept ? Opts.Accept(R) : R.isConstant());
  if (R.EffectsKept)
    SProxy.commitEffects();
  return R;
}

MandatedEvaluation evaluateMandated(
    Sema &S,
    llvm::function_ref<bool(Expr::EvalResult &, SemaProxy &)> Evaluate,
    const MandatedEvaluationOptions &Opts) {
  return evaluateMandatedImpl(S, Evaluate, Opts, /*E=*/nullptr, std::nullopt);
}

MandatedEvaluation evaluateMandated(Sema &S, const Expr *E,
                                    ConstantExprKind Kind,
                                    const MandatedEvaluationOptions &Opts) {
  return evaluateMandatedImpl(
      S,
      [&](Expr::EvalResult &Eval, SemaProxy &SProxy) {
        return E->EvaluateAsMandatedConstantExpr(Eval, S.getASTContext(),
                                                 SProxy, Kind);
      },
      Opts, E, Kind);
}

void EvalProxy::instantiateFunctionDefinition(
    SourceLocation PointOfInstantiation, FunctionDecl *Function) {
  // If the function is a specialization of a member function template which has
  // been declared a friend by another class, 'Function' might be a Decl marked
  // as an explicit specialization. Walking to the most recent Decl seems to
  // find a node that is understood to be implicitly instantiable.
  Function = Function->getMostRecentDecl();

  SemaRef.InstantiateFunctionDefinition(
      PointOfInstantiation, Function, /*Recursive=*/true,
      /*DefinitionRequired=*/true, /*AtEndOfTU=*/false);
}

} // namespace sema
} // namespace clang
