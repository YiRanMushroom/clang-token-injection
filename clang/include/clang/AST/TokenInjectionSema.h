//===--- TokenInjectionSema.h - Sema services for builtins ---- -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The services of semantic analysis that the constant evaluation of the token
// injection builtins needs, reached through SemaProxy::getTokenInjectionSema()
// of a language-mandated evaluation.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_TOKENINJECTIONSEMA_H
#define LLVM_CLANG_AST_TOKENINJECTIONSEMA_H

#include "clang/AST/SemaProxy.h"
#include "clang/Basic/SourceLocation.h"
#include <cstdint>
#include <optional>

namespace clang {

class ConstevalBlockDecl;
class CXXRecordDecl;
class Decl;
class Expr;
class TokenInjectionDump;
class TokenSequence;

/// Effects requested by the constant evaluator, and services for builtins.
///
/// Effects take place at once: later queries of the same evaluation see them.
/// Each is recorded in the journal frame of the language-mandated evaluation
/// that requested it (the frame belongs to the evaluation's SemaProxy). The
/// Sema call site that requested the evaluation commits the frame when the
/// evaluation counts as a success; otherwise the effects are undone, in
/// reverse order, when the proxy goes away. A frame committed while an
/// enclosing evaluation's frame is open (a nested evaluation, for example one
/// that a parse requested by an effect needs) joins the enclosing frame.
///
/// The evaluator does not ask for effects (the builtin fails without a note,
/// so that a function containing it is not "never a constant expression")
/// when the evaluation has no SemaProxy (it is not language-mandated: a
/// warning, folding, tooling), when it checks for a potential constant
/// expression or for undefined behavior, and in a speculative
/// sub-evaluation (__builtin_constant_p and the like).
class TokenInjectionSema {
public:
  virtual ~TokenInjectionSema() = default;

  /// \name Test effects (-fti-test-hooks)
  ///@{

  /// Increments the counter \p Key and returns its new value. Not undone:
  /// it counts the evaluations that reach it.
  virtual uint64_t testCount(int64_t Key) = 0;

  /// Parses the tokens of the string literal \p Tokens as member-declarations
  /// of \p RD, which must be being defined, at \p Loc. Returns false, after a
  /// diagnostic, if \p RD is not being defined or the tokens had errors; the
  /// failing evaluation then undoes what was parsed.
  virtual bool testAddMembers(CXXRecordDecl *RD, const Expr *Tokens,
                              SourceLocation Loc) = 0;

  ///@}

  /// \name Injection (T1-INJECT)
  ///@{

  /// queue_injection: the tokens \p Seq are parsed right after the
  /// evaluation \p Source: as declarations of \p Target (a namespace, or a
  /// class: the decorator case) or, if \p Target is null, as if they followed
  /// the consteval block (from a decorator: as define_outside). \p Site is
  /// the call of the <meta> function. The entry is dropped if the evaluation
  /// fails.
  virtual void queueInjection(InjectionSource Source, Decl *Target,
                              const TokenSequence *Seq, SourceRange Site) = 0;

  /// immediate_injection: the tokens \p Seq are parsed now, where the
  /// consteval block \p Block, whose evaluation this is, was written, as if
  /// queued. Not undone (as in GCC). Returns false, without a diagnostic, if
  /// the block is not the one the parser has just parsed (it is evaluated by
  /// a template instantiation).
  virtual bool immediateInjection(const ConstevalBlockDecl *Block,
                                  const TokenSequence *Seq,
                                  SourceRange Site) = 0;

  ///@}

  /// \name Raw-token macro calls (T2-CALL, T2-RECV)
  ///@{

  /// The operation \p Op of __builtin_ti_macro_query on the innermost macro
  /// call whose expansion is being evaluated (0: whether it is written with
  /// '->'). std::nullopt outside the evaluation of a macro call.
  virtual std::optional<int64_t> macroCallQuery(int64_t Op) = 0;

  ///@}

  /// The expansion log (-fdump-lang-injection), or null when it is off: the
  /// builtins write their records into it.
  virtual TokenInjectionDump *getInjectionDump() { return nullptr; }

  /// \name Frames of nested evaluations
  ///
  /// An evaluation started from inside a running one (a builtin evaluating
  /// another expression, interp::evaluateNested) gets its own journal frame,
  /// opened and closed within the builtin call, so that a nested evaluation
  /// that fails is undone even if the enclosing one goes on.
  ///@{

  /// Opens the frame of a nested evaluation inside the innermost open frame
  /// and returns its depth.
  virtual unsigned openNestedFrame() = 0;

  /// Closes the innermost frame, of depth \p Depth, opened by
  /// openNestedFrame(). If \p Commit (the nested evaluation succeeded), its
  /// effects join the enclosing frame; otherwise they are undone at once, in
  /// reverse order.
  virtual void closeNestedFrame(unsigned Depth, bool Commit) = 0;

  ///@}
};

} // namespace clang

#endif // LLVM_CLANG_AST_TOKENINJECTIONSEMA_H
