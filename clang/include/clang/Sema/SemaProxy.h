//=== SemaProxy.h - Sema proxy for effectual constant evaluation ----------===//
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

#ifndef LLVM_CLANG_SEMA_SEMAPROXY_H
#define LLVM_CLANG_SEMA_SEMAPROXY_H

#include "clang/AST/SemaProxy.h"
#include "clang/Basic/SourceLocation.h"
#include <memory>
#include <optional>

namespace clang {
class ConstevalBlockDecl;
class FunctionDecl;
class Sema;

namespace sema {

class EvalProxy : public clang::SemaProxy {
public:
  /// \p Block is the consteval block being evaluated, if any.
  explicit EvalProxy(clang::Sema &SemaRef,
                     const ConstevalBlockDecl *Block = nullptr);
  ~EvalProxy() override;

  void instantiateFunctionDefinition(SourceLocation PointOfInstantiation,
                                     FunctionDecl *Function) override;

  MetaSema *getMetaSema() override;

  /// The journal of evaluator-requested effects, with the frame of this
  /// evaluation innermost; null when token injection is off.
  TokenInjectionSema *getTokenInjectionSema() override;

  /// The evaluation counts as a success: the effects it requested stay (or
  /// join those of the enclosing evaluation). Without this call, they are
  /// undone when the proxy is destroyed. Called by the Sema call site, which
  /// knows the success criterion of its evaluation.
  void commitEffects() { CommitEffects = true; }

  const ConstevalBlockDecl *getConstevalBlock() const override {
    return Block;
  }

private:
  Sema &SemaRef;
  const ConstevalBlockDecl *Block;

  /// The depth of the frame of this evaluation in the effect journal, opened
  /// by the constructor when token injection is on.
  std::optional<unsigned> EffectFrame;
  bool CommitEffects = false;

  /// Created on first use: most evaluations call no metafunction that needs
  /// Sema.
  std::unique_ptr<MetaSema> Meta;
};

} // namespace sema
} // namespace clang

#endif
