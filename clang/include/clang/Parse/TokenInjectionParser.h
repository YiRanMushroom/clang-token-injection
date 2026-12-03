//===--- TokenInjectionParser.h - Token injection parser part ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// This file declares the parser part of the token injection extension
/// (clang/docs/TokenInjection.rst). TokenInjectionParser is owned by the
/// Parser, exists when token injection is enabled, and is a friend of the
/// Parser. The core parser reaches it only through the hook entry points
/// below, each called from one place guarded by LangOptions::TokenInjection.
/// Sema reaches it as its sema::TokenInjectionHandler, to parse injected
/// tokens at any time.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_PARSE_TOKENINJECTIONPARSER_H
#define LLVM_CLANG_PARSE_TOKENINJECTIONPARSER_H

#include "clang/Parse/Parser.h"
#include "clang/Sema/TokenInjectionHandler.h"

namespace clang {

class TokenInjectionParser final : public sema::TokenInjectionHandler {
public:
  /// Registers this object as Sema's token injection handler.
  explicit TokenInjectionParser(Parser &P);
  ~TokenInjectionParser() override;

  TokenInjectionParser(const TokenInjectionParser &) = delete;
  TokenInjectionParser &operator=(const TokenInjectionParser &) = delete;

  Parser &getParser() const { return P; }

  /// \name sema::TokenInjectionHandler
  ///@{
  bool ParseInjected(InjectedPosition Pos, ArrayRef<Token> Toks,
                     const InjectionContext &Ctx,
                     InjectedResult &Result) override;
  void finishInjectedClass(sema::OpenClass &OC) override;
  ExprResult ParseAsExpression(StringRef Code,
                               const llvm::StringMap<Token> &Replacements,
                               SourceLocation InjectionLoc) override;
  ///@}

  /// \name Hook entry points
  /// The hooks that take a result parameter return true when they have parsed
  /// the construct themselves and set the result; the caller then returns it.
  /// A hook that returns false has not consumed any token. The features add
  /// the calls in the core parser files together with their implementation;
  /// until then every hook does nothing.
  ///@{

  /// The start of a statement (ParseStatementOrDeclaration).
  bool onStatementStart(Parser::ParsedStmtContext StmtCtx, StmtResult &Result);

  /// The start of a namespace-scope declaration (ParseExternalDeclaration).
  bool onDeclarationStart(Parser::DeclGroupPtrTy &Result);

  /// The start of a member-declaration
  /// (ParseCXXClassMemberDeclarationWithPragmas).
  bool onMemberDeclarationStart(AccessSpecifier AS,
                                Parser::DeclGroupPtrTy &Result);

  /// A primary expression that is an identifier followed by '!'.
  bool onPrimaryExpression(ExprResult &Result);

  /// A postfix suffix '.' or '->' followed by a name and '!'; \p LHS is the
  /// object expression and receives the result.
  bool onPostfixSuffix(ExprResult &LHS);

  /// After a consteval block \p D has been parsed.
  void onAfterConstevalBlock(Decl *D);

  /// The end of the member-specification of the class \p TagDecl, before
  /// ActOnFinishCXXMemberSpecification.
  void onMemberSpecificationEnd(Decl *TagDecl);

  /// A function definition \p FnDecl, before its body is parsed.
  void onFunctionBodyStart(Decl *FnDecl);

  /// An init-declarator \p D, before its initializer is parsed.
  void onInitializerStart(Decl *D);

  /// A decorator '@' before a declaration.
  bool onDecoratorStart();

  /// The '}' of the class \p TagDecl. Returns true when the class's
  /// completion is deferred (the class becomes pending).
  bool onDeferrableClassEnd(Decl *TagDecl);

  ///@}

  /// A token sequence literal: the current token is the '{' after the '^^'
  /// at \p OpLoc (ParseTokenSequence.cpp).
  ExprResult ParseTokenSequenceLiteral(SourceLocation OpLoc);

private:
  /// The parser of one token sequence literal (ParseTokenSequence.cpp).
  class LiteralParser;

  /// Saves and restores the parser state around a nested parse of injected
  /// tokens, rebuilds the Scope chain of the site and enters the tokens
  /// (ParseTokenInjection.cpp).
  class InjectedParseScope;

  /// The late-parsed parts of the members injected into a class template
  /// specialization (ParseTokenInjection.cpp).
  class InjectedLateParts;

  /// The positions of ParseInjected (ParseTokenInjection.cpp). Each one sets
  /// up what its grammar needs around \p IPS, enters the tokens and parses
  /// them to their end.
  void parseStatementSeq(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                         const InjectionContext &Ctx, InjectedResult &Result);
  void parseMemberSpecification(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                                const InjectionContext &Ctx);
  void parseDeclarationSeq(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                           const InjectionContext &Ctx,
                           bool ReachConsumerWithEnclosing);
  void parseExpression(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                       const InjectionContext &Ctx, InjectedResult &Result);
  void parseFunctionBody(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                         const InjectionContext &Ctx,
                         bool ReachConsumerWithEnclosing);
  void parseInitializer(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                        const InjectionContext &Ctx,
                        bool ReachConsumerWithEnclosing);
  void parseMemInitializer(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                           const InjectionContext &Ctx, InjectedResult &Result);
  void parseExpressionList(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                           const InjectionContext &Ctx, InjectedResult &Result);

  /// A namespace, linkage specification or export block that is \p NS or
  /// lexically contains it is being parsed, so the declarations of \p NS
  /// will reach the ASTConsumer with the top-level declaration containing it.
  /// False for the translation unit.
  bool isBeingParsed(const DeclContext *NS) const;

  /// What the parse at \p Pos adds to \p Owner reaches the ASTConsumer with
  /// the top-level declaration that is being parsed and contains it, so the
  /// position does not hand it to the consumer itself.
  bool reachesConsumerWithEnclosing(InjectedPosition Pos,
                                    const Decl *Owner) const;

  Parser &P;
  /// The innermost nested parse of injected tokens, if any.
  InjectedParseScope *InnermostParse = nullptr;
};

} // namespace clang

#endif // LLVM_CLANG_PARSE_TOKENINJECTIONPARSER_H
