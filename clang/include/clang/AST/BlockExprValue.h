//===--- BlockExprValue.h - Jump expressions as operands (spec 16a) -------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// recon/spec/behavior.md 16a: return, break and continue are void
// expressions like a throw expression, and a branch whose value is one of
// them counts like a throw operand of ?:. With -ftoken-injection the parser
// builds them as statement expressions that end with the jump; the value of
// a block, if or switch that ends with one is such a statement expression
// too.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_BLOCKEXPRVALUE_H
#define LLVM_CLANG_AST_BLOCKEXPRVALUE_H

#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/Stmt.h"
#include "clang/Basic/Builtins.h"

namespace clang {

/// Whether \p E, an operand of ?:, never yields a value: a throw expression,
/// or a void statement expression whose last statement is return, break,
/// continue or such an expression (as the parser builds them for spec 16a),
/// or a ?: of two of them.
inline bool isJumpOperand(const Expr *E) {
  E = E->IgnoreImplicit()->IgnoreParenImpCasts();
  if (isa<CXXThrowExpr>(E))
    return true;
  // The arm of a switch with a value on an enumeration that no label
  // matches.
  if (const auto *CE = dyn_cast<CallExpr>(E))
    return CE->getBuiltinCallee() == Builtin::BI__builtin_unreachable;
  if (const auto *CO = dyn_cast<ConditionalOperator>(E))
    return CO->getType()->isVoidType() && isJumpOperand(CO->getTrueExpr()) &&
           isJumpOperand(CO->getFalseExpr());
  const auto *SE = dyn_cast<StmtExpr>(E);
  if (!SE || !SE->getType()->isVoidType() || SE->getSubStmt()->body_empty())
    return false;
  const Stmt *Last = SE->getSubStmt()->body_back();
  // A branch ending with a block that ends with the jump.
  while (const auto *C = dyn_cast<CompoundStmt>(Last)) {
    if (C->body_empty())
      return false;
    Last = C->body_back();
  }
  if (isa<ReturnStmt, BreakStmt, ContinueStmt>(Last))
    return true;
  if (const auto *LE = dyn_cast<Expr>(Last))
    return isJumpOperand(LE);
  return false;
}

/// The tails of the block expression whose block is \p S, if its value is
/// built when its template is instantiated: the statements before a '}' or a
/// case label marked as tails (CompoundStmt::endsWithTail,
/// SwitchCase::isAfterTail; labels looked through). Nested block expressions
/// have their own.
inline void collectBlockTails(Stmt *S, llvm::SmallPtrSetImpl<Stmt *> &Out) {
  auto Labeled = [](Stmt *X) {
    while (auto *SC = dyn_cast<SwitchCase>(X))
      X = SC->getSubStmt();
    return X;
  };
  if (auto *C = dyn_cast<CompoundStmt>(S)) {
    Stmt *Prev = nullptr;
    for (Stmt *X : C->body()) {
      if (auto *SC = dyn_cast<SwitchCase>(X); SC && SC->isAfterTail() && Prev)
        Out.insert(Labeled(Prev));
      Prev = X;
    }
    if (C->endsWithTail())
      Out.insert(Labeled(C->body_back()));
  }
  for (Stmt *Child : S->children())
    if (Child && !isa<StmtExpr>(Child))
      collectBlockTails(Child, Out);
}

} // namespace clang

#endif // LLVM_CLANG_AST_BLOCKEXPRVALUE_H
