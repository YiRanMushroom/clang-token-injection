//===--- SemaProxy.h - Interface to language semantics ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file defines the SemaProxy interface, used during language-mandated
//  constant evaluation to act on, and query, the representation of the program
//  according to language-defined semantics.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_SEMA_PROXY_H
#define LLVM_CLANG_AST_SEMA_PROXY_H

#include "clang/Basic/SourceLocation.h"

namespace clang {

class ConstevalBlockDecl;
class Decl;
class DeclContext;
class FunctionDecl;
class MetaSema;
class TokenInjectionSema;

/// What an evaluation that may queue injections is (token injection): the
/// evaluation of a consteval block, the run of a decorator on the
/// declaration it decorates (T4), or the run of a decorator that takes the
/// tokens of a declaration not parsed yet (spec 13.2). All null for any
/// other evaluation.
struct InjectionSource {
  /// The consteval block (C++26 [dcl.pre]) being evaluated.
  const ConstevalBlockDecl *Block = nullptr;
  /// The entity whose decorator is being run.
  const Decl *Decorated = nullptr;
  /// For a decorator taking tokens: the scope its declaration is written in.
  const DeclContext *TokenDecoratorPlace = nullptr;

  explicit operator bool() const {
    return Block || Decorated || TokenDecoratorPlace;
  }
  /// The scope the evaluation stands in.
  const DeclContext *getPlace() const;
  friend bool operator==(const InjectionSource &A, const InjectionSource &B) {
    return A.Block == B.Block && A.Decorated == B.Decorated &&
           A.TokenDecoratorPlace == B.TokenDecoratorPlace;
  }
  friend bool operator!=(const InjectionSource &A, const InjectionSource &B) {
    return !(A == B);
  }
};

/// Classes implementing SemaProxy present a restricted view of the (possibly
/// mutating) actions and queries defined by language semantics against the
/// representation of the program (i.e., the AST). Such a view is required in
/// order to evaluate certain expressions (e.g., C++'s manifestly
/// constant-evaluated expressions) according to language rules.
class SemaProxy {
public:
  virtual ~SemaProxy() = default;

  virtual void
  instantiateFunctionDefinition(SourceLocation PointOfInstantiation,
                                FunctionDecl *Function) = 0;

  // Sub-interfaces for language extensions. Each groups the services one
  // family of builtins needs, is declared in its own header and returns null
  // when the proxy does not provide it (the builtins then fail with a note).

  /// The services of semantic analysis used by the C++26 reflection
  /// metafunctions (see clang/AST/MetaSema.h).
  virtual MetaSema *getMetaSema() { return nullptr; }

  /// The services of semantic analysis used by the token injection builtins
  /// (see clang/AST/TokenInjectionSema.h): effects that take place at once and
  /// are undone if this evaluation fails, and token services. Null when token
  /// injection is off.
  virtual TokenInjectionSema *getTokenInjectionSema() { return nullptr; }

  /// What this evaluation is, if it may queue injections (InjectionSource).
  virtual InjectionSource getInjectionSource() const { return {}; }

  /// Whether the compiler only tries this evaluation, to learn whether
  /// something happens to be a constant (the constant-initialization check of
  /// a variable that is not constexpr or constinit, a narrowing check): it
  /// runs no native call, which is not a constant expression there
  /// (recon/spec/behavior.md 4.3).
  virtual bool isTried() const { return false; }

  /// The consteval block (C++26 [dcl.pre]) whose evaluation this is, or null
  /// if this is the evaluation of anything else. Metafunctions that produce
  /// injected declarations (define_aggregate) require one: a consteval block
  /// is the only plainly constant-evaluated context (P3289), and the block is
  /// where injected declarations are placed.
  const ConstevalBlockDecl *getConstevalBlock() const {
    return getInjectionSource().Block;
  }
};

} // namespace clang

#endif // LLVM_CLANG_AST_SEMA_PROXY_H
