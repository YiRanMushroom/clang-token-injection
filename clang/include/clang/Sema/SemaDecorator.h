//===--- SemaDecorator.h - Decorators @d (token injection) ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// Decorators '@d declaration' (T4-DEC; clang/docs/TokenInjection.rst): the
/// decorators run on the declared entity while it is still open and return a
/// std::meta::decorator_result, whose operations take effect at once. The
/// parser decides when (TokenInjectionParser::DecoratedDeclaration); this part
/// of Sema calls the decorators and applies their results. What a declaration
/// carries persistently is its TIDecorators attribute; the state here is only
/// that of the runs in progress.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_SEMADECORATOR_H
#define LLVM_CLANG_SEMA_SEMADECORATOR_H

#include "clang/AST/DeclarationName.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Basic/Specifiers.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"

namespace clang {
class APValue;
class CXXRecordDecl;
class Decl;
class DeclContext;
class Expr;
class Sema;
class TokenSequence;
namespace sema {
struct PendingInjection;
} // namespace sema

class SemaDecorator {
public:
  explicit SemaDecorator(Sema &S) : S(S) {}

  /// \name Decorator macros
  /// A decorator macro is a 'consteval' function
  /// 'std::meta::token_sequence m(std::meta::token_sequence args,
  /// std::meta::info target)', written '@m(...)', '@m{...}', '@m[...]' or
  /// '@m' (empty arguments), with or without '!' after the name. It is
  /// called with the bracketed tokens as written and a reflection of the
  /// entity when the decorators run; its expansion (decorators and
  /// attribute-specifiers) takes its place among them and is expanded again
  /// (GCC IMPLEMENTATION_NOTES "Decorator macros"). In TIDecorators a
  /// decorator macro is two entries: its function, and a token sequence
  /// literal of its arguments (an entry of type token_sequence is never an
  /// ordinary decorator).
  ///@{
  enum class MacroKind {
    /// Not a name of functions, or of no decorator macro.
    None,
    /// Every function the name denotes is a decorator macro.
    Macros,
    /// Some are, some are not (an error).
    Mixed,
  };
  /// What the parsed name \p E after an '@' denotes (GCC
  /// cp_decorator_macro_kind).
  static MacroKind classifyMacro(Sema &S, const Expr *E);
  /// The name of the function(s) \p E denotes, for diagnostics.
  static DeclarationName calleeName(const Expr *E);
  ///@}

  /// Attaches the TIDecorators attribute (the decorators \p Decorators, in
  /// the order written, the first '@' at \p AtLoc) to the declaration \p D.
  void attach(Decl *D, ArrayRef<Expr *> Decorators, SourceLocation AtLoc,
              bool PerSpecialization);

  /// Where the entity is when its decorators run.
  struct RunContext {
    /// A class at the '}' of its member-specification, with the parser
    /// there: add_members parses the tokens at the end of the
    /// member-specification, starting with the access \p Access in effect.
    bool AtClassEnd = false;
    AccessSpecifier Access = AS_none;
  };

  /// Runs the decorators of the TIDecorators attribute of \p D, in the order
  /// written, on the entity \p D declares, each result applied before the
  /// next decorator runs. A decorator that fails stops the others; what the
  /// earlier ones did stays.
  void run(Decl *D, const RunContext &Ctx);

  /// \name define_outside
  /// The tokens of define_outside, and of queue_injection(ts) and
  /// queue_injection(ns, ts) in a decorator, are parsed after the decorated
  /// declaration (for a member: after the outermost enclosing class).
  ///@{
  /// A decorated declaration begins ...
  void hold() { ++Holds; }
  /// ... and ends.
  void release() { --Holds; }
  /// Parses the waiting tokens, in the order they were queued, unless a
  /// decorated declaration being parsed holds them.
  void flushOutside();
  ///@}

private:
  struct Outside {
    const TokenSequence *Seq;
    /// The namespace to parse them in.
    DeclContext *Namespace;
    SourceLocation Site;
  };

  /// One operation of a decorator result (decorator_action).
  struct Operation {
    int Kind = 0;
    const TokenSequence *Tokens = nullptr;
    const Decl *Metafn = nullptr;
    DeclContext *Namespace = nullptr;
    /// The call of queue_injection that queued it; the decorator otherwise.
    SourceLocation Site;
  };

  /// Calls the decorator \p Callable on the entity \p Entity of \p D and
  /// collects its operations into \p Ops. False after a diagnostic.
  bool call(Decl *D, Decl *Entity, Expr *Callable,
            SmallVectorImpl<Operation> &Ops);
  /// The operations of what a decorator (or decorator macro) of \p D
  /// queued with queue_injection, \p Queued, appended to \p Ops: false after
  /// a diagnostic.
  bool queuedOperations(Decl *D, ArrayRef<sema::PendingInjection> Queued,
                        SmallVectorImpl<Operation> &Ops);
  /// Expands the decorator macros among the decorators \p Items of \p D
  /// (nested \p Depth expansions deep), in order, on the entity \p Entity:
  /// appends the other decorators, and those of the expansions in place of
  /// their macros, to \p Final, and the operations of what the macros
  /// queued to \p Ops. The attributes of the expansions apply to \p D as
  /// they are parsed. A macro that fails adds nothing (GCC).
  void expandMacros(Decl *D, Decl *Entity, ArrayRef<Expr *> Items,
                    unsigned Depth, SmallVectorImpl<Expr *> &Final,
                    SmallVectorImpl<Operation> &Ops);
  /// Calls the decorator macro \p Callee with its arguments \p Args on the
  /// entity \p Entity of \p D; returns its expansion (null after a
  /// diagnostic) and appends the operations of what it queued to \p Ops.
  const TokenSequence *callMacro(Decl *D, Decl *Entity, Expr *Callee,
                                 Expr *Args, SmallVectorImpl<Operation> &Ops);
  /// Reads the chain of the decorator result \p V (of type \p RD) into
  /// \p Ops.
  bool readResult(const APValue &V, const CXXRecordDecl *RD,
                  SourceLocation Loc, SmallVectorImpl<Operation> &Ops);
  /// Applies \p Op of a decorator of \p D, on the entity \p Entity.
  bool apply(Decl *D, Decl *Entity, const Operation &Op,
             const RunContext &Ctx);
  /// Parses \p Seq, injected at \p Site, as declarations of \p NS.
  void parseOutside(const TokenSequence *Seq, DeclContext *NS,
                    SourceLocation Site);

  Sema &S;
  SmallVector<Outside, 4> Waiting;
  unsigned Holds = 0;
  /// The access in effect after the members that add_members parsed last.
  AccessSpecifier LastAccess = AS_none;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMADECORATOR_H
