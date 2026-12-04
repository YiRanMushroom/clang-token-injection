//===--- SemaConstevalOnly.h - P4101 consteval-only values in Sema -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Semantic checks of P4101R1 consteval-only values (C++26):
//
// - A variable that is not constexpr shall not be initialized with a
//   consteval-only value (checkConstevalOnlyVariable for a variable with
//   constant initialization, by its value; the leaves below otherwise).
// - A consteval-only leaf is an expression that produces or designates a
//   consteval-only value: ^^x, a token sequence, the name of an immediate
//   variable or of a template parameter object with a consteval-only
//   constituent, or a constant (an evaluated immediate invocation, a
//   substituted template argument) whose value has one. A constant read of a
//   subobject whose value has none (`h.n`) is no leaf, and a call through a
//   consteval-only pointer is an immediate invocation (getConstevalOnlyCallee)
//   like a direct call. Outside an immediate
//   function context and not within an immediate invocation, a leaf is
//   immediate-escalating: it makes the enclosing immediate-escalating function
//   an immediate function (through Sema::MarkExpressionAsImmediateEscalating,
//   like the P2564 cases), and is ill-formed otherwise.
//
// The classification of values is the one walk of clang/AST/ConstevalOnly.h.
// Leaves are collected by one walk over each full-expression (default member
// initializers used by a constructor are full-expressions of it too), resolved
// at once, or, in a variable initializer, when the expression evaluation
// context ends (once it is known whether the initializer is manifestly
// constant-evaluated).
//
// Behaviour as the GCC fork (check_out_of_consteval_use, store_init_value;
// gcc/cp/reflect.cc, gcc/cp/typeck2.cc); written for this port, no code taken.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_SEMACONSTEVALONLY_H
#define LLVM_CLANG_SEMA_SEMACONSTEVALONLY_H

#include "clang/Sema/Sema.h"

namespace clang {

class CallExpr;
class ConstantExpr;
class Expr;
class FunctionDecl;
class VarDecl;

/// Whether expressions built in the current expression evaluation context are
/// tracked as possibly immediate-escalating ([expr.const]): the context is
/// potentially evaluated, not an immediate function context, not
/// manifestly constant-evaluated, not a default argument or default member
/// initializer being checked, and no immediate invocation is being rebuilt.
/// Shared by the P2564 references to immediate functions and the P4101 leaves.
bool tracksImmediateEscalation(const Sema &S);

/// Whether an immediate-escalating expression of the context \p Rec makes the
/// enclosing function an immediate function (instead of being ill-formed).
bool escalatesInContext(const Sema &S,
                        const Sema::ExpressionEvaluationContextRecord &Rec);

/// Whether \p E is a consteval-only leaf (see above).
bool isConstevalOnlyLeaf(const ASTContext &Ctx, const Expr *E);

/// The immediate function that the call \p Call calls through a consteval-only
/// value (a pointer or pointer to member function read from an immediate
/// variable or template parameter object, `b(1)` for `constexpr auto b =
/// plus1;`), or null. Such a call is an immediate invocation, like a direct
/// call of that function: a constant one is fine anywhere, and the callee is
/// then no consteval-only leaf (GCC 9b278db6e55).
FunctionDecl *getConstevalOnlyCallee(const ASTContext &Ctx,
                                     const CallExpr *Call);

/// Collects the consteval-only leaves of the full-expression \p FE and
/// resolves them (escalation or error), or keeps them for the end of the
/// context in a variable initializer.
void checkConstevalOnlyFullExpr(Sema &S, Expr *FE);

/// At the end of the expression evaluation context \p Rec: resolves the kept
/// leaves and the evaluated immediate invocations \p Evaluated whose value has
/// a consteval-only constituent.
void resolveConstevalOnlyLeaves(Sema &S,
                                Sema::ExpressionEvaluationContextRecord &Rec,
                                ArrayRef<ConstantExpr *> Evaluated);

/// A variable \p VD that is not constexpr and has constant initialization:
/// diagnoses a consteval-only constituent of its value.
void checkConstevalOnlyVariable(Sema &S, VarDecl *VD);

/// Notes why \p FD (an immediate-escalating function that became an immediate
/// function) is immediate, if it is because of a consteval-only leaf. Returns
/// whether it found one.
bool noteConstevalOnlyEscalationReason(Sema &S, const FunctionDecl *FD);

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMACONSTEVALONLY_H
