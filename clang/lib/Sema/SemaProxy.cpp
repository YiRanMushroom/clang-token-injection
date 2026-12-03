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
#include "clang/AST/Decl.h"
#include "clang/Sema/EffectJournal.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"

namespace clang {
namespace sema {

EvalProxy::EvalProxy(clang::Sema &SemaRef, const ConstevalBlockDecl *Block)
    : SemaRef(SemaRef), Block(Block) {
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
