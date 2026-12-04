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

#include "clang/AST/TokenRecorder.h"
#include "clang/Parse/Parser.h"
#include "clang/Sema/TokenInjectionHandler.h"
#include "llvm/ADT/DenseSet.h"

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
  void InjectAtConstevalBlock(const ConstevalBlockDecl *Block,
                              const TokenSequence *Seq,
                              SourceRange Site) override;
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

  /// The end of a statement \p Res parsed by ParseStatementOrDeclaration
  /// into the statement list \p Stmts in context \p StmtCtx after the labels
  /// \p PrecedingLabels. If it is a consteval block whose queue was drained
  /// as statements, they follow it: in a compound statement, the block and
  /// the statements are appended to \p Stmts and \p Res becomes empty;
  /// otherwise \p Res becomes a compound statement of them.
  void onStatementEnd(Parser::StmtVector &Stmts,
                      Parser::ParsedStmtContext StmtCtx,
                      ArrayRef<LabelDecl *> PrecedingLabels, StmtResult &Res);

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

  /// Token reflections: the tokens of the part \p Part of \p D, from the
  /// token at \p First to the one before the current token, have just been
  /// cached for parsing later; records their range in the TokenRecorder
  /// (ParseTokenReflections.cpp). Called where default arguments, default
  /// member initializers and member function bodies are cached.
  void onTokensOf(TokenRecorder::Part Part, Decl *D, SourceLocation First);

  ///@}

  /// Registers, for one member-declaration of the class \p TagDecl
  /// (ParseCXXClassMemberDeclarationWithPragmas), the access in effect in the
  /// member-specification, \p AS: the members a consteval block in the
  /// declaration injects start with it, and an access-specifier among them
  /// stays in effect after them, as if written in place.
  class MemberAccessScope {
  public:
    MemberAccessScope(TokenInjectionParser &TIP, AccessSpecifier &AS,
                      Decl *TagDecl)
        : TIP(TIP), Prev(TIP.InnermostMemberAccess), AS(AS),
          TagDecl(TagDecl) {
      TIP.InnermostMemberAccess = this;
    }
    ~MemberAccessScope() { TIP.InnermostMemberAccess = Prev; }
    MemberAccessScope(const MemberAccessScope &) = delete;
    MemberAccessScope &operator=(const MemberAccessScope &) = delete;

  private:
    friend class TokenInjectionParser;
    TokenInjectionParser &TIP;
    MemberAccessScope *Prev;
    AccessSpecifier &AS;
    Decl *TagDecl;
  };

  /// A token sequence literal: the current token is the '{' after the '^^'
  /// at \p OpLoc (ParseTokenSequence.cpp).
  ExprResult ParseTokenSequenceLiteral(SourceLocation OpLoc);

  /// The grammar positions of the macro-call splice sites. An expansion is
  /// spliced like a C macro everywhere (GCC); the position decides the ';'
  /// rule and what an erroneous call leaves behind.
  enum class MacroCallSite {
    Statement,         ///< ParseStatementOrDeclarationAfterAttributes
    Declaration,       ///< ParseExternalDeclaration
    MemberDeclaration, ///< ParseCXXClassMemberDeclarationWithPragmas
    DeclSpecifier,     ///< ParseDeclarationSpecifiers
    DeclSpecifierScan, ///< isCXXDeclarationSpecifier (tentative twin)
    CastExpression,    ///< ParseCastExpression
    BinaryOperator,    ///< ParseRHSOfBinaryExpression
  };

  /// A macro-call splice site (ParseMacroCall.cpp). The core parser calls this
  /// at every place where it chooses a production from the kind of the current
  /// token and a raw-token macro call name!(...) may start, including the
  /// tentative twin of such a choice (the declaration-specifier scanner).
  ///
  /// If the current token starts a call that is expanded here, the call is
  /// evaluated and replaced by its expansion in the token stream, permanently
  /// even under backtracking (Preprocessor::SpliceTokens); the current token
  /// becomes the first token of the expansion, or the token after the call if
  /// the expansion is empty, and the result is true: the caller parses the
  /// production from the new current token. Otherwise the result is false and
  /// nothing has been consumed. Inactive (one test) unless a feature that
  /// splices is enabled, so the sites need no guard.
  bool trySpliceMacroCall(MacroCallSite Site) {
    return SpliceSitesActive &&
           P.Tok.isOneOf(tok::identifier, tok::annot_cxxscope,
                         tok::coloncolon) &&
           spliceMacroCall(Site);
  }

private:
  /// Makes \p Toks, tokens of a token sequence about to be parsed (already
  /// relocated to the injection site), what the parser reads: each value or
  /// entity token becomes the tokens that designate it, and module and import
  /// declarations are diagnosed and dropped. Every path that hands injected
  /// tokens to the parser calls it (InjectedParseScope::enterTokens, the
  /// expansion of a macro call) (ParseTokenInjection.cpp).
  void prepareInjectedTokens(SmallVectorImpl<Token> &Toks);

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
                                const InjectionContext &Ctx,
                                InjectedResult &Result);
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

  /// Parses \p Seq, injected at \p Site, as what the consteval block
  /// \p Block (which has just been parsed, or is being evaluated) injects:
  /// into the namespace \p Target, or, if it is null, in place after the
  /// block (T1-INJECT).
  void injectAtBlock(const ConstevalBlockDecl *Block, Decl *Target,
                     const TokenSequence *Seq, SourceRange Site);

  /// The innermost member-declaration of \p RD being parsed, if any.
  MemberAccessScope *findMemberAccess(const CXXRecordDecl *RD) const;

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

  /// trySpliceMacroCall() after its quick test.
  bool spliceMacroCall(MacroCallSite Site);

  /// The test hook __ti_test_splice!(tokens) (-fti-test-hooks): a macro that
  /// expands to its argument tokens. A second evaluation of one call, which
  /// only a splice lost by a backtrack can cause, is an error.
  bool spliceTestMacroCall();

  /// A raw-token macro call [::] nested-name-specifier_opt name!(...),
  /// name![...] or name!{...} (-fproc-macro, T2-CALL): evaluated through
  /// SemaTokenInjection::ActOnMacroCall and spliced. At the start of a
  /// statement, declaration or member-declaration a ';' right after the call
  /// goes with it if the expansion ends with ';'. An erroneous call becomes an
  /// invalid expression where one can stand, and nothing elsewhere.
  bool spliceRawMacroCall(MacroCallSite Site);

  /// -fti-splice-stress: a run of tokens from the current one is replaced by
  /// itself, once per location of its first token. The run is an identifier
  /// or a nested-name-specifier annotation followed by an identifier, and
  /// then any '::', '.' or '->' followed by an identifier, like the receiver
  /// of a call obj.m!(...), which is spliced from its start (T2-RECV): so the
  /// stress also covers runs of several tokens, and runs that the token cache
  /// holds annotated but its unannotated backtrack copies do not.
  bool spliceStressRun();

  /// Replaces the tokens from \p Begin to the current token by \p Expansion
  /// and consumes the current token.
  void spliceTokens(Preprocessor::CurrentTokenMark Begin,
                    ArrayRef<Token> Expansion);

  static bool spliceSitesActive(const LangOptions &LangOpts) {
    return LangOpts.TokenInjectionTestHooks || LangOpts.TokenSpliceStress ||
           LangOpts.ProcMacro;
  }

  Parser &P;
  /// The innermost nested parse of injected tokens, if any.
  InjectedParseScope *InnermostParse = nullptr;

  /// Whether trySpliceMacroCall() can splice.
  const bool SpliceSitesActive = spliceSitesActive(P.getLangOpts());
  /// The calls of __ti_test_splice evaluated so far.
  llvm::DenseSet<SourceLocation> EvaluatedTestCalls;
  /// The starts of the runs replaced by -fti-splice-stress so far.
  llvm::DenseSet<SourceLocation> StressedRuns;

  /// The innermost member-declaration being parsed, if any.
  MemberAccessScope *InnermostMemberAccess = nullptr;
  /// The consteval block at block scope whose queue has just been drained,
  /// and the statements it produced, for onStatementEnd.
  Decl *DrainedBlock = nullptr;
  SmallVector<Stmt *, 8> DrainedStmts;
};

} // namespace clang

#endif // LLVM_CLANG_PARSE_TOKENINJECTIONPARSER_H
