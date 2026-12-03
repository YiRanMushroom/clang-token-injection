//===--- ParseTokenInjection.cpp - Parser part of token injection ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the parser part of the token injection extension: the
// hook entry points of TokenInjectionParser.
//
//===----------------------------------------------------------------------===//

#include "clang/Parse/TokenInjectionParser.h"

using namespace clang;

TokenInjectionParser::TokenInjectionParser(Parser &P) : P(P) {}

TokenInjectionParser::~TokenInjectionParser() = default;

bool TokenInjectionParser::onStatementStart(Parser::ParsedStmtContext StmtCtx,
                                            StmtResult &Result) {
  return false;
}

bool TokenInjectionParser::onDeclarationStart(Parser::DeclGroupPtrTy &Result) {
  return false;
}

bool TokenInjectionParser::onMemberDeclarationStart(
    AccessSpecifier AS, Parser::DeclGroupPtrTy &Result) {
  return false;
}

bool TokenInjectionParser::onPrimaryExpression(ExprResult &Result) {
  return false;
}

bool TokenInjectionParser::onPostfixSuffix(ExprResult &LHS) { return false; }

void TokenInjectionParser::onAfterConstevalBlock(Decl *D) {}

void TokenInjectionParser::onMemberSpecificationEnd(Decl *TagDecl) {}

void TokenInjectionParser::onFunctionBodyStart(Decl *FnDecl) {}

void TokenInjectionParser::onInitializerStart(Decl *D) {}

bool TokenInjectionParser::onDecoratorStart() { return false; }

bool TokenInjectionParser::onDeferrableClassEnd(Decl *TagDecl) { return false; }
