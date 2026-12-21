//===--- MandatedEvaluation.h - Language-mandated constant evaluation -----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The one way Sema evaluates an expression that the language requires to be a
// constant expression (an immediate invocation, a converted or integral
// constant expression, a consteval block, a constant initializer or
// destruction, a concept atom, a static_assert message, a splice operand,
// ...): the evaluation runs with a Sema proxy, so it may instantiate
// functions, call metafunctions and request effects; it counts as a constant
// expression only without notes; and the effects it requested are kept exactly
// when the evaluation is accepted (by default: when it is a constant
// expression), otherwise undone. Call sites differ only in which evaluator
// entry they run and what they do with the result.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_MANDATEDEVALUATION_H
#define LLVM_CLANG_SEMA_MANDATEDEVALUATION_H

#include "clang/AST/APValue.h"
#include "clang/AST/Expr.h"
#include "clang/AST/SemaProxy.h"
#include "clang/Basic/PartialDiagnostic.h"
#include "clang/Sema/ConstexprErroneous.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SmallVector.h"
#include <functional>

namespace clang {
class ConstevalBlockDecl;
class Sema;
class SemaProxy;

namespace sema {

/// The result of a language-mandated constant evaluation.
struct MandatedEvaluation {
  /// The value; meaningful when Evaluated (a constant only if isConstant()).
  APValue Val;
  /// Why the expression is not a constant expression, if it is not.
  SmallVector<PartialDiagnosticAt, 8> Notes;
  /// The evaluator produced a value (possibly with notes).
  bool Evaluated = false;
  /// As Expr::EvalStatus.
  bool HasSideEffects = false;
  bool HasUndefinedBehavior = false;
  /// The effects the evaluation requested were kept.
  bool EffectsKept = false;

  /// The expression is a constant expression.
  bool isConstant() const {
    return Evaluated && Notes.empty();
  }
  /// The evaluation ended at a constexpr error (P2758) that was already
  /// reported: callers treat the expression as invalid without diagnosing it
  /// as non-constant on top of it.
  bool alreadyDiagnosed() const { return isConstexprErroneous(Notes); }
};

struct MandatedEvaluationOptions {
  /// What is being evaluated, if it may queue injections: a consteval block
  /// or a decorator run (told to metafunctions).
  InjectionSource Source;
  /// Notes of the MS-compatibility relaxations (converted constant
  /// expressions), if the caller handles them.
  SmallVectorImpl<PartialDiagnosticAt> *ExtendedNotes = nullptr;
  /// False for a tentative evaluation: its effects are never kept, a later
  /// evaluation of the same expression applies them.
  bool KeepEffects = true;
  /// The compiler only tries the evaluation (SemaProxy::isTried).
  bool Tried = false;
  /// -fconsteval-profile: where the evaluation is, when neither an
  /// expression nor Source says it.
  SourceLocation Loc;
  /// Whether the evaluation is accepted, so that its effects are kept, when
  /// that is not just isConstant(): a further requirement on the value (e.g.
  /// "is a reflection"), or a language rule that accepts more (e.g. folding as
  /// an extension). Owns the callable, so a lambda may be assigned directly.
  std::function<bool(const MandatedEvaluation &)> Accept;
};

/// Run \p Evaluate, an evaluator entry given the status to fill in (whose
/// Diag collects the notes) and the Sema proxy; it returns whether it
/// produced a value, stored in the status's Val or wherever it writes.
MandatedEvaluation
evaluateMandated(Sema &S,
                 llvm::function_ref<bool(Expr::EvalResult &, SemaProxy &)>
                     Evaluate,
                 const MandatedEvaluationOptions &Opts = {});

/// Evaluate \p E, which the language requires to be a constant expression.
MandatedEvaluation
evaluateMandated(Sema &S, const Expr *E,
                 ConstantExprKind Kind = ConstantExprKind::Normal,
                 const MandatedEvaluationOptions &Opts = {});

/// Evaluates now, as the end of the context would, the immediate invocations
/// of \p Var's initializer, if its initializer context is the current one and
/// has any: the context's immediate invocations are then done. Returns
/// whether there were any and all of them have values (a failed one has been
/// diagnosed).
bool evaluateInitializerInvocations(Sema &S, VarDecl *Var);

} // namespace sema
} // namespace clang

#endif // LLVM_CLANG_SEMA_MANDATEDEVALUATION_H
