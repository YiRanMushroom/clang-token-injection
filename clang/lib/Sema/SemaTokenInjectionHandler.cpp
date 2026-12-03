//===--- SemaTokenInjectionHandler.cpp - Sema side of parsing tokens ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the Sema side of parsing injected tokens: injection
// sites and access to the parser's handler.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/DeclBase.h"
#include "clang/AST/DeclCXX.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Sema/TokenInjectionHandler.h"
#include <algorithm>

using namespace clang;

sema::TokenInjectionHandler::~TokenInjectionHandler() = default;

bool sema::TokenInjectionHandler::ParseInjectedStatements(
    const InjectionSite &Site, ArrayRef<Token> Toks,
    SmallVectorImpl<Stmt *> &Out) {
  InjectedResult Result;
  bool OK = ParseInjected(InjectedPosition::StatementSeq, Toks,
                          InjectionContext(Site), Result);
  Out.append(Result.Stmts.begin(), Result.Stmts.end());
  return OK;
}

bool sema::TokenInjectionHandler::ParseInjectedMemberDeclarations(
    CXXRecordDecl *Class, AccessSpecifier AS, const InjectionSite &Site,
    ArrayRef<Token> Toks) {
  InjectionContext Ctx(Site);
  Ctx.Owner = Class;
  Ctx.Access = AS;
  InjectedResult Result;
  return ParseInjected(InjectedPosition::MemberSpecification, Toks, Ctx,
                       Result);
}

bool sema::TokenInjectionHandler::ParseInjectedNamespaceDeclarations(
    DeclContext *NS, const InjectionSite &Site, ArrayRef<Token> Toks) {
  InjectionContext Ctx(Site);
  Ctx.Owner = Decl::castFromDeclContext(NS);
  InjectedResult Result;
  return ParseInjected(InjectedPosition::DeclarationSeq, Toks, Ctx, Result);
}

ExprResult
sema::TokenInjectionHandler::ParseInjectedExpression(const InjectionSite &Site,
                                                     ArrayRef<Token> Toks) {
  InjectedResult Result;
  ParseInjected(InjectedPosition::Expression, Toks, InjectionContext(Site),
                Result);
  return Result.Expr;
}

InjectionSite InjectionSite::capture(Scope *S, DeclContext *Context,
                                     unsigned TemplateDepth,
                                     SourceLocation Loc) {
  InjectionSite Site;
  Site.Context = Context;
  Site.TemplateDepth = TemplateDepth;
  Site.Loc = Loc;

  // Scopes of classes and namespaces are rebuilt from the DeclContext chain;
  // the translation unit scope is shared.
  bool InsideFunction = true;
  for (; S && S->getParent(); S = S->getParent()) {
    Frame F;
    if (S->isTemplateParamScope()) {
      F.IsTemplateParams = true;
    } else {
      DeclContext *Entity = S->getEntity();
      if (Entity && !Entity->isFunctionOrMethod())
        continue;
      if (InsideFunction)
        F.Flags = S->getFlags() & (Scope::BreakScope | Scope::ContinueScope |
                                   Scope::SwitchScope);
    }
    for (Decl *D : S->decls())
      if (auto *ND = dyn_cast<NamedDecl>(D))
        if (ND->getDeclName())
          F.Decls.push_back(ND);
    if (S->isFunctionScope())
      InsideFunction = false;
    if (!F.Decls.empty() || F.Flags)
      Site.Frames.push_back(std::move(F));
  }
  std::reverse(Site.Frames.begin(), Site.Frames.end());
  return Site;
}

sema::TokenInjectionHandler *
SemaTokenInjection::requireTokenInjectionHandler(SourceLocation Loc) {
  if (!Handler)
    Diag(Loc, diag::err_ti_no_parser);
  return Handler;
}
