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
#include "clang/AST/TokenSequence.h"
#include "clang/Parse/Parser.h"
#include "clang/Sema/SemaDecorator.h"
#include "clang/Sema/TokenInjectionHandler.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include <utility>

namespace clang {

class TokenInjectionParser final : public sema::TokenInjectionHandler,
                                   public TIPlainMacroHandler {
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
  void InjectAtInstantiation(Decl *Target, const TokenSequence *Seq,
                             SourceRange Site, const InjectionSite &At,
                             AccessSpecifier &Access,
                             llvm::function_ref<void(ArrayRef<Stmt *>)>
                                 OnStatement) override;
  size_t replacementDeclarationEnd(ArrayRef<Token> Toks, size_t &Begin,
                                   bool InStatement = false) override;
  void parseParameterDefaultArguments(FunctionDecl *FD) override;
  void moveParameterDefaultArgument(const ParmVarDecl *From,
                                    ArrayRef<ParmVarDecl *> To) override;
  void defineInBlock(const TokenSequence *Seq, SourceLocation Site) override;
  ExprResult InjectExpressionAtInstantiation(
      const TokenSequence *Seq, SourceRange Site, const InjectionSite &At,
      const FunctionDecl *OperatorMacro = nullptr) override;
  /// The class template whose kept member list an out-of-class definition
  /// at \p SS (with \p TemplateInfo) belongs to, or null.
  CXXRecordDecl *keptOutOfClassTarget(
      const CXXScopeSpec &SS, const Parser::ParsedTemplateInfo &TemplateInfo);
  /// Keeps the out-of-class definition from its 'template' to the last
  /// token consumed, then \p Tail, with \p RD.
  void keepOutOfClass(CXXRecordDecl *RD,
                      const Parser::ParsedTemplateInfo &TemplateInfo,
                      ArrayRef<Token> Tail);
  void ReadOutOfClassDefinition(ArrayRef<Token> Toks,
                                const InjectionSite &At) override;
  void ReadClassMembersAtInstantiation(CXXRecordDecl *Copy,
                                       ArrayRef<Token> Bases,
                                       ArrayRef<Token> Toks,
                                       const InjectionSite &At,
                                       SourceRange Braces) override;
  void ReadTemplateBodyAtInstantiation(FunctionDecl *Pattern,
                                       ArrayRef<Token> Toks,
                                       const InjectionSite &At) override;
  void ReadInjectedBody(FunctionDecl *FD, ArrayRef<Token> Toks,
                        const InjectionSite &At) override;

  /// Under -fexperimental-macro-support: whether the tokens \p Toks of
  /// a function body use a macro, a block or a decorator: a macro call
  /// name!(...), an identifier that names a macro declared without '!',
  /// 'consteval {', 'static {' or '@', outside token sequence literals.
  bool templateBodyUsesMacros(ArrayRef<Token> Toks);
  bool TokensUseMacros(ArrayRef<Token> Toks) override {
    return templateBodyUsesMacros(Toks);
  }
  /// What storeTemplateBody did with a body.
  enum class StoredBody {
    /// It uses macros or blocks: \p Toks hold it, to be kept.
    Kept,
    /// It is put back to be read now, as if at the instantiation, followed by
    /// a marker; finishAsIfBody ends it (a name that leaves out
    /// 'typename' or 'template' drops that read, and the body is kept).
    AsIf,
    /// It is put back to be read now (delayed template parsing).
    Parsed,
  };
  /// Stores the function body that starts at the current token in \p Toks
  /// (macros declared without '!' not expanded) and says what is done with
  /// it. \p SiteScope: the scope whose names the body sees, for keeping it.
  StoredBody storeTemplateBody(CachedTokens &Toks, Scope *SiteScope);
  /// The body \p Toks of the function template pattern \p FD, in the scope
  /// \p S (its template parameters'), is kept and read at each
  /// instantiation (SemaTokenInjection::BuildKeptTemplateBody).
  void keepTemplateBody(FunctionDecl *FD, CachedTokens &Toks, Scope *S);
  /// After the body of \p FD that storeTemplateBody put back (AsIf): goes
  /// past its marker; if the read was dropped, \p FD's body is kept.
  void finishAsIfBody(Decl *FD);
  /// Under -frelaxed-dependent-names: the body \p Toks of the
  /// templated member function \p FD, about to be parsed in the class, is
  /// read as if at the instantiation: its marker is appended to \p Toks;
  /// finishAsIfBody after it. False if it is read as usual.
  bool beginAsIfMemberBody(FunctionDecl *FD, CachedTokens &Toks);
  /// The body of the lambda being parsed, at its '{': a generic lambda
  /// without a capture-default keeps it if it uses macros or blocks, or if
  /// its read leaves out 'typename' or 'template'; otherwise it
  /// is parsed now.
  StmtResult parseLambdaBody();
  /// In template code about to be read at an
  /// instantiation, each pack expansion whose pattern holds a macro call or
  /// a block is expanded first: one copy of the pattern per element, the
  /// element's pack named P...[i] in it, then read in place. \p Params: the
  /// parameters of the function whose body \p Toks is, if any (not in scope
  /// yet). Packs are otherwise found by lookup in the current scope.
  void expandPackPatterns(SmallVectorImpl<Token> &Toks,
                          ArrayRef<ParmVarDecl *> Params = {},
                          bool Statement = false);
  /// At the start of a statement of a function body read at an
  /// instantiation, expands the packs of the statement's own tokens (for
  /// one with a header, of the header), so that the statements before it
  /// are known to Sema: a name before a '<' is looked up as declared.
  void expandPacksOfStatement();
  /// If the tokens from the \p I-th one after the current token on are a
  /// macro call (any name form, any bracket or none) or a '(consteval { })'
  /// block, the index of its last token; else 0. (What a call after a
  /// string literal inserts is joined with it.)
  unsigned callEndAt(unsigned I);
  /// What the capture-default of the generic lambda being parsed
  /// captures when its body \p Toks (from its '{') is kept.
  void captureNamedInKeptBody(ArrayRef<Token> Toks);
  /// Walks \p Toks, the tokens of a body, through the parser tentatively
  /// (they are left as they are): \p Name is called for each name it uses
  /// (not after '.', '->' or '::'), with whether the body declares it
  /// where it is used, and \p This for each 'this'.
  void scanKeptBody(ArrayRef<Token> Toks,
                    llvm::function_ref<void(const Token &, bool Local)> Name,
                    llvm::function_ref<void(SourceLocation)> This);
  struct KeptBodyScanner;
  /// At a statement of a compound statement: if the as-if body being read
  /// was dropped, the rest of it is skipped (the statement loops end).
  void skipDroppedAsIfBody();
  /// At the start of a statement of an as-if body: a dependent qualified
  /// name without 'typename' followed by a declarator ('T::type * p;',
  /// 'T::type & r = x;'), which Clang reads as an expression, drops it.
  void checkOmittedTypename();
  bool DropAsIfBody() override;

  /// A part of a template read at the instantiation that is one expression.
  enum class KeptExpression {
    /// A default argument, after its '='.
    DefaultArgument,
    /// A variable template's initializer, after its '='.
    Initializer,
    /// The operand of 'noexcept', after its '('.
    Noexcept,
  };
  /// The keep* functions and the template-code hooks of the upstream parser
  /// (expandPacksOfStatement, skipDroppedAsIfBody, checkOmittedTypename,
  /// storeTemplateBody) are called only under -fexperimental-macro-support:
  /// the caller tests the option (one bool in the upstream parser's paths);
  /// they do not test it again. Hooks that are no-ops without the data the
  /// option makes (DropAsIfBody, the isKnown* queries) are called always.
  ///
  /// The expression part \p Part
  /// that starts at the current token, if it uses macros or blocks, is kept
  /// as one waiting expression of its tokens (InjectedTokensExpr), read at
  /// the instantiation with the arguments known. Unset (the tokens put back)
  /// if it does not, or if it is a braced list.
  ExprResult keepTemplateExpression(KeptExpression Part);
  /// After the '{' of the member
  /// specification of \p TagDecl: the member list of a class template that
  /// uses macros, or, with -frelaxed-dependent-names, leaves out 'template'
  /// before a dependent template-id, is kept as tokens, up to its '}'
  /// (true). In the read of a kept member list, the copy gets the bases of
  /// the pattern.
  bool keepClassMembers(Decl *TagDecl);
  /// Whether the member list \p Toks names a member template of a template
  /// type parameter without 'template': T::tmpl<int> (also after
  /// 'typename'), T::A::f<0>.
  bool omitsDependentTemplateKeyword(ArrayRef<Token> Toks);
  /// In the read of a kept member list for \p RD: \p RD gets the bases of
  /// \p Pattern, unless they were kept with the member list.
  void takePatternBases(CXXRecordDecl *RD, const CXXRecordDecl *Pattern);
  /// Keeps the member list \p Toks of \p TagDecl (\p RD), and its kept
  /// bases if \p BasesKept, as a TIKeptMembersAttr; reads its constructor
  /// declarations for deduction guides.
  void keepMemberList(Decl *TagDecl, CXXRecordDecl *RD, ArrayRef<Token> Toks,
                      bool BasesKept);
  /// At the ':' of the base clause of \p TagDecl: a base clause of a class
  /// template that uses macros is kept, up to the '{' (true); the member list
  /// is then kept too.
  bool keepClassBases(Decl *TagDecl);
  /// Before the body of the function definition \p D: an out-of-class
  /// definition of a member of a class template whose member list is kept
  /// is kept, from its 'template' to the end of its body (true), and read
  /// into each copy (SemaTokenInjection::readOutOfClassDefinitions).
  bool keepOutOfClassDefinition(Declarator &D,
                                const Parser::ParsedTemplateInfo &TemplateInfo);
  /// After the declarator \p D of a variable: the same for an out-of-class
  /// definition of a static data member (to its ';').
  bool keepOutOfClassVariable(Declarator &D,
                              const Parser::ParsedTemplateInfo &TemplateInfo);
  /// At the '{' (or base clause) of the class \p SS::name: the same for an
  /// out-of-class definition of a member class (to its '}'); the declaration
  /// specifiers are then an error, without a diagnostic.
  bool keepOutOfClassClass(const CXXScopeSpec &SS,
                           const Parser::ParsedTemplateInfo &TemplateInfo);
  /// The class whose base clause was kept, and its tokens.
  const CXXRecordDecl *KeptBasesOf = nullptr;
  CachedTokens KeptBases;
  /// The cached body \p Toks of the templated member function
  /// \p FD, if it uses macros, is kept and read when the member is
  /// instantiated (true).
  bool keepMemberBody(FunctionDecl *FD, CachedTokens &Toks);
  /// The cached body \p Toks of
  /// the member function \p FD of the specialization whose injected members
  /// finishInjectedClass parses is kept, with the site of the injection, as
  /// a template's body is (SemaTokenInjection::BuildKeptTemplateBody), and
  /// read when the function is used (true).
  bool keepInjectedBody(FunctionDecl *FD, CachedTokens &Toks);
  /// For class template argument deduction: reads the declarations, without
  /// bodies, of the constructors written at the top level of the kept member
  /// list \p Toks of \p TagDecl into the pattern, so that implicit deduction
  /// guides come from them. One that fails (a member's name, ...) is dropped.
  /// \p Once: the expansions of their macro calls, which ran once.
  void readKeptConstructors(
      Decl *TagDecl, CXXRecordDecl *RD, ArrayRef<Token> Toks,
      SmallVectorImpl<std::pair<SourceLocation, const TokenSequence *>> &Once);
  /// Reads \p Toks, one kept constructor declaration of \p TagDecl with the
  /// access \p AS, as readKeptConstructors does; its declarations, or null
  /// if it failed (and was dropped).
  Parser::DeclGroupPtrTy readKeptConstructor(
      Decl *TagDecl, CXXRecordDecl *RD, DeclSpec::TST TagType,
      ArrayRef<Token> Toks, AccessSpecifier AS,
      SmallVectorImpl<std::pair<SourceLocation, const TokenSequence *>> &Once);
  /// Makes \p Toks, then ';' and an eof marked with \p EndMark, the next
  /// tokens, before the current one.
  void enterKeptDeclaration(ArrayRef<Token> Toks, const void *EndMark);
  /// The constructor declarations of a kept member list are being read.
  bool ReadingKeptConstructors = false;

  ExprResult ParseAsExpression(StringRef Code,
                               const llvm::StringMap<Token> &Replacements,
                               SourceLocation InjectionLoc) override;
  void BeginWellFormedTrials(const InjectionSource &Source,
                             DeclContext *Place, SourceRange Site) override;
  WellFormedTrial RunWellFormedTrial(ArrayRef<sema::PendingInjection> Before,
                                     const TokenSequence *Seq,
                                     SourceRange Site) override;
  void EndWellFormedTrials() override;
  unsigned inputSession(const InjectionSource &Source) override;
  TokenInjectionSema::InputRead inputToken(unsigned Session, unsigned Offset,
                                           Token &Tok) override;

  /// During a trial: the parser has passed the cut-off token (it
  /// acted on it, or consumed it).
  bool pastCutOff() const;
  /// During IsWellFormed: the current token is the cut-off token (the parser
  /// has not acted on it yet).
  bool atCutOffToken() const;
  /// During a trial: the class being defined whose late-parsed parts (of
  /// the members the trial added) are being parsed, or null.
  const CXXRecordDecl *trialLateClass() const { return TrialLateClass; }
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

  /// After a block-level statement, which began at \p Begin and produced
  /// \p Stmts from index \p First on: a decorated declaration of a
  /// templated function becomes a placeholder, and what
  /// define_outside put into the block follows it.
  void onBlockStatementEnd(Parser::StmtVector &Stmts, unsigned First,
                           SourceLocation Begin, bool InStmtExpr);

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

  /// What onExpressionStatement() did.
  enum class ExprStmtHookResult {
    /// Nothing was consumed: the caller parses the expression statement.
    None,
    /// The expression of the statement has been parsed into the hook's
    /// \p Expr; the caller goes on with what follows it (the ';').
    Expression,
    /// The statement was a receiver macro call; its expansion has replaced
    /// it and has been parsed as a statement into the hook's \p Result,
    /// which the caller returns.
    Restarted,
  };

  /// The start of an expression statement (ParseExprStatement, after the
  /// statement was classified as one). A receiver macro call obj.name!(...)
  /// that is the whole statement (a call outside brackets whose closing
  /// bracket is not followed by a token that continues an expression) is a
  /// statement macro: its expansion replaces the statement from its first
  /// token, receiver included (ParseMacroCall.cpp).
  ExprStmtHookResult onExpressionStatement(Parser::ParsedStmtContext StmtCtx,
                                           StmtResult &Result,
                                           ExprResult &Expr);

  /// The postfix suffix '.' or '->' after the object \p LHS: if it starts a
  /// receiver macro call obj.name!(...) (-fproc-macro), the call is
  /// evaluated with the tokens of the postfix-expression as its receiver,
  /// and its expansion replaces the whole postfix-expression so far, from
  /// the start registered by the innermost PostfixStartScope; that construct
  /// is then parsed again from the expansion into \p LHS and the result is
  /// true: the caller returns \p LHS (no further suffix belongs to it). An
  /// invalid object makes the call erroneous: it is consumed, \p LHS stays
  /// invalid and the result is true. At the call that
  /// onExpressionStatement() has chosen as the statement macro, the result
  /// is true with nothing consumed. Otherwise false, nothing consumed.
  bool trySpliceReceiverCall(ExprResult &LHS) {
    return ReceiverSitesActive && P.Tok.isOneOf(tok::period, tok::arrow) &&
           spliceReceiverCall(LHS);
  }

  /// \name Operator macros (ParseMacroCall.cpp)
  /// An operator expression whose overload resolution selects an operator
  /// macro is replaced by the expansion of impl(receiver, args): the tokens
  /// from the first token of the expression to its last are replaced, and
  /// the parse goes on from the expansion as it would have from those tokens
  /// (the expansion is put in parentheses: a decision already made, such as
  /// the precedence of the operators around the expression, stays).
  ///@{

  /// The first token of an operand, marked for the splice.
  struct OperandStart {
    SourceLocation Loc;
    Preprocessor::CurrentTokenMark Mark;
  };

  /// The shapes of operator expressions; where the receiver and args are.
  enum class OperatorForm {
    /// @a: receiver = the operand, from OperandBegin to the current token;
    /// no args. The cast-expression registered by the innermost
    /// PostfixStartScope starts at the operator and is parsed again.
    Prefix,
    /// a@ (postfix ++ and --), the operator being the current token:
    /// receiver = the postfix-expression from OperandBegin, which is where
    /// the innermost PostfixStartScope starts; parsed again from there.
    Postfix,
    /// a[...] and a(...), OpLoc being the opening bracket and the closing
    /// one the current token: receiver = the postfix-expression as for
    /// Postfix; args = the tokens from ArgsBegin to the closing bracket.
    Bracket,
    /// a @ b (also @=, = and the comma), the operator at OpLoc: receiver =
    /// the left operand from *LeftStart; args = the right operand, from
    /// ArgsBegin to the current token. The expansion is parsed again as a
    /// cast-expression, and the binary-expression parse goes on after it.
    Binary,
  };

  struct OperatorSite {
    OperatorForm Form;
    SourceLocation OpLoc;
    /// Prefix: the first token of the operand. Postfix and Bracket: the
    /// first token of the operand expression.
    SourceLocation OperandBegin;
    /// Bracket and Binary: the first token of args.
    SourceLocation ArgsBegin;
    /// Binary: the start of the left operand (leftOperandStart()).
    std::optional<OperandStart> LeftStart;
    /// The parsed receiver and args, for the parse cache (null where there
    /// are none, or several, as for a call).
    Expr *ReceiverExpr = nullptr;
    Expr *ArgsExpr = nullptr;
    /// The macro, if it was selected before (selectRawBracketMacro).
    FunctionDecl *Selected = nullptr;
  };

  /// At the opening bracket of a[...] or a(...) (\p Op, at
  /// \p OpLoc; the tokens between the brackets begin at \p ArgsBegin) after
  /// the object \p Object: if an operator macro declared with '...'
  /// accepts the object, the tokens up to the closing bracket are its
  /// operands as written, and the expansion is the result. std::nullopt
  /// otherwise (nothing consumed).
  std::optional<ExprResult> parseRawBracketOperator(OverloadedOperatorKind Op,
                                                    SourceLocation OpLoc,
                                                    SourceLocation ArgsBegin,
                                                    Expr *Object);

  /// For ParseRHSOfBinaryExpression: the start of the left operand \p LHS,
  /// the cast-expression parsed last, if it is known (-fproc-macro).
  std::optional<OperandStart> leftOperandStart(const ExprResult &LHS) const;

  /// Builds the operator expression \p Site with \p Build into \p Result.
  /// If overload resolution selects an operator macro for it (-fproc-macro),
  /// the macro is expanded over the expression (OperatorForm), the expansion
  /// is parsed into \p Result and the result is true: the caller returns
  /// \p Result as the whole construct (Prefix, Postfix, Bracket) or goes on
  /// with the binary operators after it (Binary). An erroneous expansion is
  /// diagnosed: \p Result is invalid, nothing is replaced and the result is
  /// false, as when no macro is selected.
  bool buildOperator(const OperatorSite &Site,
                     llvm::function_ref<ExprResult()> Build,
                     ExprResult &Result);
  ///@}

  /// \name The parse cache
  ///
  /// The receiver of a macro call, the
  /// arguments of an expression macro and the operands of an operator macro
  /// have been parsed before the macro runs (the pieces of the parse cache).
  /// The first place where the tokens of a piece appear whole and in order in
  /// the expansion becomes one annot_ti_parsed_operand token that stands for
  /// the parsed expression; each further place becomes one such token
  /// without the expression, whose tokens are parsed again as one operand.
  /// Where the function or the kind of context differs from the call (a
  /// lambda in the expansion, sizeof, noexcept, a requires-expression), the
  /// tokens are parsed again there as well.
  ///@{

  /// The value of an annot_ti_parsed_operand token (a piece of the parse
  /// cache, or an element token: clang/AST/TokenSequence.h).
  using ParsedOperand = clang::ParsedOperand;

  /// The primary-expression of the annot_ti_parsed_operand token that is the
  /// current token (ParseCastExpression) (ParseMacroCall.cpp).
  ExprResult parseParsedOperand();

  /// The tokens that the annot_ti_parsed_operand token \p Tok stands for,
  /// for a raw-token macro argument list or a token sequence literal that
  /// takes it.
  static ArrayRef<Token> getParsedOperandTokens(const Token &Tok) {
    return static_cast<const ParsedOperand *>(Tok.getAnnotationValue())
        ->Tokens;
  }
  ///@}

  /// After a consteval block \p D has been parsed.
  void onAfterConstevalBlock(Decl *D);

  /// At the end of the translation unit: parses the statements queued by
  /// std::meta::at_runtime, each in the dynamic initializer of a variable of
  /// its own, in the order of the calls (also those that queues while they
  /// are parsed). Returns whether there were any.
  bool emitAtRuntime();

  /// A function definition \p FnDecl, before its body is parsed (after its
  /// late-parsed attributes): the decorators of the declaration, if they are
  /// pending, are taken and run on the function. Before they run,
  /// the written body is consumed into \p Body (so that function_body_of
  /// sees it); afterwards \p Body holds the body to parse: the written one,
  /// or the one std::meta::set_body gave.
  enum class BodyAction {
    /// The body is in the input.
    Input,
    /// \p Body was filled: the caller parses it as a token stream.
    Cached,
    /// The written body was consumed and is not parsed: the function was
    /// replaced (std::meta::replace); the caller ends it without a body.
    Skip,
  };
  BodyAction onFunctionBodyStart(Decl *FnDecl, CachedTokens &Body);

  /// The function \p FnDecl is defined as deleted or defaulted: that is its
  /// body, so the pending decorators run now, before it takes effect.
  /// Returns true if they gave the function a body (std::meta::
  /// set_body) or replaced it: then '= delete' or '= default' is not
  /// applied.
  bool onDeletedOrDefaulted(Decl *FnDecl);

  /// The body std::meta::set_body gave to \p FD, relocated to the
  /// declaration (where \p Body begins, or its end), into \p Body (a constructor body without ctor-initializer
  /// keeps the one \p Body had). False if none was set.
  bool takeSetBody(const FunctionDecl *FD, CachedTokens &Body);

  /// The initializer std::meta::set_initializer gave to the variable or
  /// data member \p D, relocated to the declaration, into
  /// \p Init (empty: removed). False if none was set.
  bool takeSetInitializer(const Decl *D, CachedTokens &Init);

  /// At the end of the decorated declaration \p D: if it declares a
  /// function without a body to which its decorators gave one (set_body),
  /// the function is defined with it (a member with the bodies of its
  /// class); if it declares a non-static data member without a default
  /// member initializer to which its decorators gave one (set_initializer),
  /// the member gets it, parsed with the others at the end of the class.
  void applyGivenCode(Decl *D);

  /// An init-declarator or the member-declarator of a static data member
  /// \p D, before its initializer is parsed (or found absent): if \p D is a
  /// variable (or the variable of a variable template), the pending
  /// decorators of the declaration are taken and run on it. Before
  /// they run, the written initializer is consumed; afterwards the
  /// initializer to parse (the written one or the one std::meta::
  /// set_initializer gave, perhaps none) is entered as a token stream ending
  /// in an eof token for \p D (Entered): the caller parses the initializer
  /// from the current token and then calls onInitializerEnd. If a decorator
  /// replaced the variable (std::meta::replace), the written initializer is
  /// consumed and not parsed (Skip): the caller neither initializes the
  /// variable nor default-initializes it.
  enum class InitAction { None, Entered, Skip };
  InitAction onInitializerStart(Decl *D);

  /// After the initializer (perhaps none) of \p D, which began at
  /// \p InitStart: if onInitializerStart entered it (\p Entered), the rest of
  /// a given initializer is an error and the stream's eof is consumed;
  /// otherwise the tokens of the initializer of a variable are recorded
  /// (TokenRecorder::Part::Initializer).
  void onInitializerEnd(Decl *D, SourceLocation InitStart, bool Entered);

  /// The function declarator \p D, before its parameter-declaration-clause:
  /// whether its default arguments are cached and parsed after the
  /// decorators of the declaration: \p D is the first function
  /// declarator of a decorated declaration outside a class, and declares a
  /// function. The default arguments of a member function declared in its
  /// class wait for the end of the class anyway.
  bool defersDefaultArguments(const Declarator &D);

  /// The cached default argument \p Toks ('=' and the argument) of the
  /// parameter \p Param, deferred by defersDefaultArguments.
  void deferDefaultArgument(Decl *Param, std::unique_ptr<CachedTokens> Toks);
  /// The tokens of the default argument \p Param wrote (from '='), cached
  /// by the parser, for std::meta::decl_of while it is not parsed.
  void recordUnparsedDefaultArgument(Decl *Param, const CachedTokens &Toks);

  /// The decorators written on a parameter-declaration.
  struct ParameterDecorators {
    SmallVector<Expr *, 2> Callables;
    /// The first '@'.
    SourceLocation AtLoc;
    /// A decorator that takes tokens rewrote the parameter into none.
    bool Discarded = false;
    /// In a class template: the decorators that take tokens, and the tokens
    /// of the parameter-declaration they rewrite for each specialization;
    /// with a macro, no decorators and the parameter-declaration as written
    /// from its first '@', read again for each specialization.
    SmallVector<Expr *, 1> PerSpecialization;
    const TokenSequence *Tokens = nullptr;
    bool empty() const { return Callables.empty(); }
  };
  /// The first parameter of a parameter-declaration-clause that a decorator
  /// taking tokens or a macro rewrote.
  struct ParameterRewrites {
    SourceLocation At;
    bool ByMacro = false;
    /// Of a member function: the rewritten parameter-declarations as written
    /// (TIWrittenParameters).
    SmallVector<Token, 16> Written;
    /// In a definition outside the class, while the parameters a rewrite
    /// produced are parsed: the token that follows them, the one after the
    /// decorated parameter as written.
    SourceLocation RewrittenUntil;
  };
  /// Parses the decorators at the current token, if any, of a parameter of
  /// the function or lambda \p Function (null: of a function type, where
  /// they are an error). A decorator that takes tokens, or a macro, rewrites
  /// the parameter-declaration at once, before it is parsed; noted in
  /// \p Rewrites.
  void parseParameterDecorators(ParameterDecorators &Out, Declarator *Function,
                                ParameterRewrites &Rewrites);
  /// At the end of the parameter-declaration-clause of \p Function: a
  /// rewrite in \p Rewrites is an error if a parameter declared with 'auto'
  /// made \p Function a template.
  void checkParameterRewrites(Declarator &Function,
                              const ParameterRewrites &Rewrites);
  /// At a parameter's default argument in a definition outside the class:
  /// the parameters a rewrite produced repeat the declaration's, whose
  /// default arguments stay the function's, so theirs is skipped.
  void skipRewrittenDefaultArgument(ParameterRewrites &Rewrites);
  /// Gives the parameter \p Param its decorators \p D; they run once its
  /// function is declared (SemaDecorator::runParameterDecorators), or on
  /// each specialization of its class.
  void attachParameterDecorators(Decl *Param, const ParameterDecorators &D);
  /// The cached body \p Body of the member function \p FD defined in its
  /// class: if decorators rewrite its parameters for each specialization,
  /// kept for them (TIWrittenBody), and the template's own body becomes
  /// empty.
  void keepWrittenBody(FunctionDecl *FD, CachedTokens &Body);
  /// The cached default argument \p Toks (null: none written) of the
  /// decorated parameter \p Param of a function that makes no default
  /// argument wait: read after the decorators of its parameters
  /// (parseParameterDefaultArguments).
  void deferParameterDefaultArgument(Decl *Param,
                                     std::unique_ptr<CachedTokens> Toks);

  /// Before the cached default argument \p Toks (null: none) of \p Param is
  /// parsed: the one std::meta::set_initializer gave replaces it (none if
  /// the sequence was empty), and one for a parameter that has a default
  /// argument from an earlier declaration is an error (and is dropped).
  void takeSetDefaultArgument(ParmVarDecl *Param,
                              std::unique_ptr<CachedTokens> &Toks);

  /// The default arguments of \p Method (a function or function template)
  /// were found wrong once parsed: notes at the calls of set_initializer
  /// that gave or removed any of them.
  void noteSetDefaultArguments(Decl *Method);

  /// The end of the init-declarator or member-declarator that declared
  /// \p D, before the ',' or ';' after it: if \p D is a function or a
  /// variable that is not a template, the pending decorators of the
  /// declaration are taken and run on it, on what has been parsed through
  /// the declarator.
  void onInitDeclaratorEnd(Decl *D);

  /// The declarator after the comma at \p CommaLoc in a simple-declaration
  /// or member-declaration: an error if the declaration is decorated (a
  /// decorated declaration declares a single entity).
  void onSecondDeclarator(SourceLocation CommaLoc);

  /// An explicit instantiation begins: an error if the declaration is
  /// decorated, whatever it instantiates; its decorators are
  /// dropped.
  void onExplicitInstantiation();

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

  /// \name Decorators (ParseDecorator.cpp)
  /// '@d1 @d2 ... declaration' under -fdecorators. A site that may begin a
  /// declaration constructs a DecoratedDeclaration when atDecorator(); the
  /// decorators are then pending for that declaration, which is parsed as
  /// usual. The first hook that applies takes them and runs them on the
  /// entity while it is open (a class-specifier at its '}', a function
  /// definition before its body, a variable before its initializer); if none
  /// did, they run when the declaration ends, on the entity it added to its
  /// scope. Constructs inside the declaration that are not part of it
  /// (compound statements, class and namespace bodies) hide them.
  ///@{

  /// The grammar positions where decorators are recognized.
  enum class DecoratorSite {
    Namespace,         ///< ParseExternalDeclaration
    Member,            ///< ParseCXXClassMemberDeclaration
    Block,             ///< ParseStatementOrDeclarationAfterAttributes
    AfterTemplateHead, ///< ParseDeclarationAfterTemplate
    Enumerator,        ///< ParseEnumBody
    /// A for-init, an init-statement, a condition or a range-for:
    /// the declaration ends at ';', ')' or ':', which is not part of it.
    Statement,
  };

  /// Where a static block ('static { ... }') is parsed.
  enum class StaticBlockSite { Namespace, Member, Block };
  /// What tryEnterStaticBlock did: nothing (no static block), entered the
  /// declarations, or dropped the block after an error.
  enum class StaticBlock { None, Entered, Dropped };

  /// At `static {`: replaces the block by the declaration of a variable,
  /// named so that it cannot be written, that the block initializes:
  ///   static bool __static_block.N = ([] { BLOCK } (), true);
  /// `[&]` in a function. In a class the block is the body of a static
  /// member function (a complete-class context) that an inline static data
  /// member calls. That variable gives the block its time and its once (an
  /// internal-linkage variable, an inline static data member, a static
  /// local). If the tokens were replaced (Entered), the caller parses the
  /// declarations (in a class: the function, then the variable) and passes
  /// the variable to finishStaticBlock.
  StaticBlock tryEnterStaticBlock(StaticBlockSite Site) {
    if (P.Tok.isNot(tok::kw_static) || !P.getLangOpts().TokenInjection)
      return StaticBlock::None;
    return enterStaticBlock(Site);
  }
  /// tryEnterStaticBlock after 'static'.
  StaticBlock enterStaticBlock(StaticBlockSite Site);
  /// Makes \p Toks, then the current token, the next tokens, and goes to the
  /// first.
  void enterTokensBeforeCurrent(SmallVectorImpl<Token> &Toks);
  /// Whether a static block here is a member of a local class (or of a class
  /// nested in one), which has no static data member to run it.
  bool inLocalClass() const;
  /// A name for the next static block here, in \p Name and as an
  /// identifier, that names nothing yet.
  IdentifierInfo *nextStaticBlockName(std::string &Name);
  /// After the declaration of a static block's variable: it declares no
  /// name (implicit, so members_of leaves it out), and in a class it is
  /// emitted (and instantiated with a specialization) though not used.
  void finishStaticBlock(Decl *D);

  /// Where an external declaration starts: expands the raw-token macro calls
  /// there and parses a static block. Returns the result of the declaration
  /// when it ends here (the static block's variable, or none when the calls
  /// left no declaration), std::nullopt when the caller parses the
  /// declaration from the current token.
  std::optional<Parser::DeclGroupPtrTy>
  parseAtExternalDeclaration(ParsedAttributes &Attrs,
                             ParsedAttributes &DeclSpecAttrs,
                             ParsingDeclSpec *DS);
  /// Whether the current token begins a module or import declaration.
  bool atModuleOrImportDeclaration();

  /// Whether the current token begins decorators, or the first declaration
  /// of the tokens of a replacement (parseReplacement), which is parsed as a
  /// decorated declaration also without decorators.
  bool atDecorator() {
    return (P.Tok.is(tok::at) && P.getLangOpts().Decorators) ||
           (PendingReplacement &&
            !llvm::is_contained(PendingReplacementPrefix,
                                P.Tok.getLocation())) ||
           attributesThenDecorator();
  }

  /// Whether GNU or Microsoft attribute-specifiers ('__attribute__((...))',
  /// '__declspec(...)') begin at the current token and a decorator follows
  /// them: decorators and attributes mix in any order.
  bool attributesThenDecorator();

  /// Whether the tokens of a replacement wait to be parsed, put before the
  /// current token by the declaration just decorated (parseReplacement).
  bool hasPendingReplacement() const { return PendingReplacement != nullptr; }

  /// Default arguments that wait for decorators: each parameter and its
  /// cached tokens (null: none written).
  using DeferredDefaultArguments =
      SmallVector<std::pair<Decl *, std::unique_ptr<CachedTokens>>, 2>;

  /// One decorated declaration being parsed.
  class DecoratedDeclaration {
  public:
    /// Parses the decorators at the current '@' and the attribute-specifiers
    /// after them, which join \p Attrs (attributes may be written before or
    /// after the decorators). \p Before are attributes the caller parsed
    /// before them, into another list (GNU attributes).
    DecoratedDeclaration(TokenInjectionParser &TIP, DecoratorSite Site,
                         ParsedAttributes &Attrs,
                         const ParsedAttributes *Before = nullptr);
    /// The end of the declaration: runs the decorators if no hook took them,
    /// on the entity the declaration added to its scope.
    ~DecoratedDeclaration();
    DecoratedDeclaration(const DecoratedDeclaration &) = delete;
    DecoratedDeclaration &operator=(const DecoratedDeclaration &) = delete;
    /// Whether something runs on the entity.
    bool hasWork() const {
      return !Decorators.empty() || Replacing || !PreOps.empty();
    }

  private:
    friend class TokenInjectionParser;
    /// The replacement whose tokens begin with this declaration, if the
    /// pending one does (\p Attrs, \p Before: attributes parsed already).
    void takePendingReplacement(const ParsedAttributes &Attrs,
                                const ParsedAttributes *Before);
    /// Parses the decorators and attribute-specifiers in any order, running
    /// those that take the tokens. \p AfterDecorators receives where the
    /// declaration begins. False if a decorator had errors.
    bool parseDecoratorsAndAttributes(ParsedAttributes &Attrs,
                                      SourceLocation &AfterDecorators);
    /// The `export` or `extern "C"` without braces before the declaration:
    /// recorded in Prefix, or put back where runTokenDecorators took it.
    void placeLinkagePrefix(SourceLocation &AfterDecorators);
    TokenInjectionParser &TIP;
    /// The pending declaration this one hides while it is parsed.
    DecoratedDeclaration *Prev;
    DecoratorSite Site;
    /// The location of the first '@'.
    SourceLocation AtLoc;
    /// The decorators (callables, and a decorator macro as two entries, see
    /// TIDecorators), in the order written.
    SmallVector<Expr *, 2> Decorators;
    /// Written after a template-head or in a templated entity: they run on
    /// each specialization.
    bool PerSpecialization = false;
    /// The entity a hook took the decorators for, if any.
    Decl *Taken = nullptr;
    /// The lexical context of the declaration and its last declaration before
    /// it, to find what the declaration added.
    DeclContext *Context = nullptr;
    Decl *LastBefore = nullptr;
    /// The number of using-directives of the current scope before the
    /// declaration (at block scope they are not in the context).
    unsigned UsingDirectivesBefore = 0;
    /// The second declarator was diagnosed.
    bool DiagnosedSecondDeclarator = false;
    /// The number of errors before the declaration: "must be followed by a
    /// declaration" only if parsing it gave none.
    unsigned ErrorsBefore = 0;
    /// The index in the TokenRecorder of the first token after the
    /// decorators, if it is recorded: where the declaration as written
    /// begins (std::meta::declaration_tokens_of).
    std::optional<unsigned> FirstToken;
    /// `export` and `extern "string"` without braces written before the
    /// declaration: not part of it; a replacement is parsed
    /// inside them.
    SmallVector<Token, 3> Prefix;
    /// Put after the tokens of a replacement (endStatementDeclaration).
    SmallVector<Token, 1> Suffix;
    /// The first function declarator of the declaration has been seen
    /// (defersDefaultArguments), and its default arguments wait for the
    /// decorators.
    bool SawFunctionDeclarator = false;
    bool DefaultArgumentsDeferred = false;
    /// Those default arguments, cached.
    DeferredDefaultArguments DeferredDefaultArgs;
    /// The replacement whose tokens this declaration begins:
    /// its entity must be of the name and kind of the replaced one, and
    /// inherits what waited for that.
    std::unique_ptr<SemaDecorator::Replacement> Replacing;
    /// What the decorators that ran on the tokens of the declaration
    /// returned for the entity, applied before its decorators.
    SmallVector<SemaDecorator::Operation, 2> PreOps;
  };

  /// Ends the decorated declaration \p D of a statement place, if
  /// any (DecoratorSite::Statement). Returns whether its entity was replaced:
  /// the tokens of the replacement are then the next ones, to be parsed as
  /// a declaration of that place, followed by \p After if given (the ':' of
  /// a range-for whose range was parsed).
  bool endStatementDeclaration(std::optional<DecoratedDeclaration> &D,
                               std::optional<Token> After = std::nullopt);
  /// \p T follows, in replacing tokens, the declaration of a
  /// statement place that \p End ends: the syntax error there.
  void diagnoseAfterStatementDeclaration(const Token &T, tok::TokenKind End);

  /// Hides the pending decorated declaration while a construct inside it
  /// that is not part of it is parsed (a compound statement, a namespace
  /// body).
  class HideDecorators {
  public:
    explicit HideDecorators(TokenInjectionParser &TIP)
        : TIP(TIP), Saved(std::exchange(TIP.PendingDecorated, nullptr)) {}
    ~HideDecorators() { TIP.PendingDecorated = Saved; }
    HideDecorators(const HideDecorators &) = delete;
    HideDecorators &operator=(const HideDecorators &) = delete;

  private:
    TokenInjectionParser &TIP;
    DecoratedDeclaration *Saved;
  };

  /// The member-specification of the class \p TagDecl, from
  /// ActOnStartCXXMemberDeclarations to the end of ParseCXXMemberSpecification:
  /// takes the pending decorators (the class-specifier is the declaration's)
  /// and hides them for the member-specification.
  class ClassBody {
  public:
    ClassBody(TokenInjectionParser &TIP, Decl *TagDecl);
    /// Restores the pending decorators of the enclosing declaration. (The
    /// outermost class parses what waits for it after leaving its scope.)
    ~ClassBody();
    ClassBody(const ClassBody &) = delete;
    ClassBody &operator=(const ClassBody &) = delete;

    /// The '}', before ActOnFinishCXXMemberSpecification, with the access
    /// \p AS in effect: runs the decorators taken for the class.
    void end(AccessSpecifier AS);

  private:
    TokenInjectionParser &TIP;
    Decl *TagDecl;
    DecoratedDeclaration *Saved;
    /// The decorated declaration whose decorators the class took.
    DecoratedDeclaration *Took = nullptr;
  };
  ///@}

  /// One member-declaration of the class \p TagDecl
  /// (ParseCXXClassMemberDeclarationWithPragmas), for the symbol names of
  /// added members (SemaAddedMembers.cpp) and the final class definitions
  /// (-fdump-lang-class-final): a member-declaration is added if its first
  /// token comes from injected tokens (a token sequence, a macro expansion)
  /// other than those the class is defined in. finish() hands what an added one
  /// declared and its tokens as written to Sema
  /// (SemaTokenInjection::onAddedMemberDeclaration), and, with the dump on,
  /// every member-declaration to the dump (TokenInjectionDump::noteMember).
  class MemberDeclarationScope {
  public:
    MemberDeclarationScope(TokenInjectionParser &TIP, Decl *TagDecl);
    ~MemberDeclarationScope();
    MemberDeclarationScope(const MemberDeclarationScope &) = delete;
    MemberDeclarationScope &operator=(const MemberDeclarationScope &) = delete;
    /// The member-declaration ended, having declared \p G.
    void finish(DeclGroupRef G);
    /// Decorators written at \p AtLoc ended before the token at \p Next:
    /// if they begin the member-declaration, its tokens for the dump begin
    /// at \p Next (DecoratedDeclaration).
    void decoratorsEnd(SourceLocation AtLoc, SourceLocation Next) {
      if (AtLoc == First)
        DumpFirst = Next;
    }

  private:
    TokenInjectionParser &TIP;
    MemberDeclarationScope *Outer;
    /// The class, if the member-declaration is added or the dump is on.
    CXXRecordDecl *Class = nullptr;
    /// Whether it is added, and the entry of InjectedLog it comes from.
    bool Added = false;
    unsigned Entry = 0;
    /// Its first token; the first one after its decorators.
    SourceLocation First, DumpFirst;
  };

  /// Registers that a postfix-expression may start at the current token: in
  /// ParseCastExpression (after the macro calls at its start are spliced),
  /// and where a postfix-expression starts inside one without a
  /// cast-expression of its own (the parenthesized operand of sizeof).
  /// \p Restart parses the construct again from the current token, after a
  /// receiver macro call has replaced the tokens from the start
  /// (trySpliceReceiverCall). Inactive without -fproc-macro.
  class PostfixStartScope {
  public:
    PostfixStartScope(TokenInjectionParser &TIP,
                      llvm::function_ref<ExprResult()> Restart)
        : TIP(TIP), Restart(Restart) {
      if (!TIP.ReceiverSitesActive)
        return;
      Prev = TIP.InnermostPostfixStart;
      Start = TIP.P.Tok.getLocation();
      Mark = TIP.P.PP.markCurrentToken(TIP.P.Tok);
      Active = true;
      TIP.InnermostPostfixStart = this;
    }
    ~PostfixStartScope() {
      if (!Active)
        return;
      TIP.InnermostPostfixStart = Prev;
      // The left operand of a binary operator that follows (unless the
      // tokens from Start have been replaced: the restarted parse registered
      // its own start).
      if (!Restarted)
        TIP.LastCastStart = OperandStart{Start, Mark};
    }
    PostfixStartScope(const PostfixStartScope &) = delete;
    PostfixStartScope &operator=(const PostfixStartScope &) = delete;

  private:
    friend class TokenInjectionParser;
    TokenInjectionParser &TIP;
    llvm::function_ref<ExprResult()> Restart;
    PostfixStartScope *Prev = nullptr;
    /// The first token of the postfix-expression.
    SourceLocation Start;
    Preprocessor::CurrentTokenMark Mark;
    bool Active = false;
    /// A macro expansion has replaced the tokens from Start, and the
    /// construct has been parsed again (Restart).
    bool Restarted = false;
    /// The scope starts the leading cast-expression of the expression
    /// statement being classified by onExpressionStatement(), possibly
    /// parsed again after a receiver macro call at its start.
    bool Leading = false;
  };

  /// A token sequence literal: the current token is the '{' after the '^^'
  /// at \p OpLoc (ParseTokenSequence.cpp).
  ExprResult ParseTokenSequenceLiteral(SourceLocation OpLoc);

  /// The hiding marker: under -ftoken-injection, 'new' followed
  /// by an identifier where a declarator-id may follow marks that
  /// declarator-id. The callers (the declarator parsers and their tentative
  /// twin) consume it just before the declarator-id; whether a statement is a
  /// declaration is decided as without the marker.
  bool atHidingMarker() const {
    return P.getLangOpts().TokenInjection && P.Tok.is(tok::kw_new) &&
           P.NextToken().is(tok::identifier);
  }

  /// The grammar positions of the macro-call splice sites. An expansion is
  /// spliced like a C macro everywhere; the position decides the ';'
  /// rule and what an erroneous call leaves behind.
  enum class MacroCallSite {
    Statement,         ///< ParseStatementOrDeclarationAfterAttributes
    Declaration,       ///< ParseExternalDeclaration
    MemberDeclaration, ///< ParseCXXClassMemberDeclarationWithPragmas
    Enumerator,        ///< ParseEnumBody (what an enumerator-list item may be)
    DeclSpecifier,     ///< ParseDeclarationSpecifiers
    DeclSpecifierScan, ///< isCXXDeclarationSpecifier (tentative twin)
    CastExpression,    ///< ParseCastExpression
    BinaryOperator,    ///< ParseRHSOfBinaryExpression
    Name,              ///< spliceMacroCallsAtName()
  };
  /// A macro call where the operand of '^^' starts, expanded as where a type
  /// starts (trySpliceMacroCall): not a macro declared without '!', which is
  /// no call there, qualified or not ('^^gl::X' reflects the macro).
  bool trySpliceReflectOperandCall();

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
    if (!SpliceSitesActive || NoSplice)
      return false;
    switch (P.Tok.getKind()) {
    case tok::identifier:
    case tok::annot_cxxscope:
    case tok::coloncolon:
    case tok::annot_template_id:
    case tok::l_splice:
    case tok::annot_splice:
    case tok::l_paren:
      return spliceMacroCall(Site);
    default:
      return spliceKeywordMacroCall(Site);
    }
  }

  /// Expands the macro calls at the current token, and those their
  /// expansions begin with.
  void spliceMacroCalls(MacroCallSite Site) {
    while (trySpliceMacroCall(Site))
      ;
  }

  /// Expands the macro calls at the current token where the parser is about
  /// to read a name, a contextual keyword, or what follows a declarator, or
  /// an item of a list that is not an expression (a mem-initializer, a
  /// capture, a template parameter, an attribute). Nothing stands for an
  /// erroneous call there.
  void spliceMacroCallsAtName() { spliceMacroCalls(MacroCallSite::Name); }

  /// The start of a decl-specifier-seq in the context \p DSC
  /// (ParseDeclarationSpecifiers, before anything is parsed): a declaration
  /// of an expression or operator macro (-fproc-macro),
  /// 'friend_opt consteval name ! ( parameter-list ) = impl ;' or
  /// 'friend_opt consteval operator-function-id ( parameter-list ) = impl ;',
  /// is rewritten in the token stream to 'friend_opt consteval decltype(auto)
  /// name ( parameter-list ) ;' (a leading 'this' dropped; 'friend' added at
  /// class scope); impl is parsed as the operand of '^^' and recorded with
  /// the form in \p DS (DeclSpec::setTIMacro) (ParseMacroCall.cpp).
  void onDeclSpecifiersStart(DeclSpec &DS, Parser::DeclSpecContext DSC) {
    if (ReceiverSitesActive && P.Tok.isOneOf(tok::kw_consteval, tok::kw_friend))
      rewriteMacroDeclaration(DS, DSC);
  }

  /// An unqualified use of a macro declared without '!', where
  /// the preprocessor lexes its name (ParseMacroCall.cpp).
  bool expandPlainMacro(Token &Name, bool HasArgs) override;

private:
  /// A piece of the parse cache: tokens of a macro call parsed as \p E.
  struct ParsedPiece {
    SmallVector<Token, 8> Tokens;
    Expr *E;
  };
  using ParsedPieces = SmallVector<ParsedPiece, 2>;

  /// A place in an expansion where the tokens of a piece appear: the tokens
  /// [Begin, End) become one annot_ti_parsed_operand token, with the
  /// expression if \p First.
  struct ParsedRun {
    unsigned Begin, End;
    const ParsedPiece *Piece;
    bool First;
  };

  /// Makes \p Toks, tokens of a token sequence about to be parsed (already
  /// relocated to the injection site), what the parser reads: each value or
  /// entity token becomes the tokens that designate it, and module and import
  /// declarations are diagnosed and dropped. Every path that hands injected
  /// tokens to the parser calls it (InjectedParseScope::enterTokens, the
  /// expansion of a macro call) (ParseTokenInjection.cpp).
  /// The places \p Runs of the parse cache (findParsedRuns(), before the
  /// tokens were relocated) become annot_ti_parsed_operand tokens after the
  /// tokens are logged.
  void prepareInjectedTokens(SmallVectorImpl<Token> &Toks,
                             ArrayRef<ParsedRun> Runs = {});

  /// Adds the tokens \p Toks parsed as \p E to \p Pieces if the expression
  /// can stand for them (ParseMacroCall.cpp).
  static void noteParsedPiece(ParsedPieces &Pieces, ArrayRef<Token> Toks,
                              Expr *E);

  /// The places in \p Toks, a macro's expansion as it returned it, from the
  /// token \p From on, where the pieces \p Pieces appear whole as
  /// expressions of their own (ParseMacroCall.cpp).
  static void findParsedRuns(ArrayRef<Token> Toks, unsigned From,
                             const ParsedPieces &Pieces,
                             SmallVectorImpl<ParsedRun> &Runs);

  /// Whether the parsed expression that begins at \p ExprBegin begins at the
  /// token at \p Start in the token stream: the same location, or an
  /// annot_ti_parsed_operand token there whose expression begins at
  /// \p ExprBegin.
  bool beginsAt(SourceLocation ExprBegin, SourceLocation Start) const {
    if (ExprBegin == Start)
      return true;
    auto It = ParsedOperandStarts.find(ExprBegin.getRawEncoding());
    return It != ParsedOperandStarts.end() && It->second == Start;
  }

  /// The parser of one token sequence literal (ParseTokenSequence.cpp).
  class LiteralParser;

  /// The parser of one raw-token macro call, plain or with a receiver, and
  /// its splice (ParseMacroCall.cpp).
  class MacroCallParser;

  /// See onDeclSpecifiersStart() (ParseMacroCall.cpp).
  void rewriteMacroDeclaration(DeclSpec &DS, Parser::DeclSpecContext DSC);
  struct MacroDeclarationRewriter;

  /// The operator macro selected for the operator expression \p Site, if
  /// any; when it was not selected before, \p Build builds the expression
  /// into \p Result to select it.
  FunctionDecl *selectOperatorMacro(const OperatorSite &Site,
                                    llvm::function_ref<ExprResult()> Build,
                                    ExprResult &Result);
  /// What an operator macro's expansion replaces: from Start (none if the
  /// start is not known), with the receiver from ReceiverBegin to
  /// ReceiverEnd; with ReplacesCurrent the current token too; Scope: the
  /// postfix-expression parsed again.
  struct OperatorReplacement {
    std::optional<OperandStart> Start;
    PostfixStartScope *Scope = nullptr;
    SourceLocation ReceiverBegin, ReceiverEnd;
    bool ReplacesCurrent = false;
  };
  OperatorReplacement operatorReplacement(const OperatorSite &Site);
  /// The tokens that stand for the operator expression \p Site: \p Seq, the
  /// macro's result, in parentheses, relocated into \p Range. \p Runs: where
  /// the operands \p Receiver and \p Args as parsed (\p Pieces) stand in the
  /// tokens between the parentheses.
  SmallVector<Token, 32>
  operatorExpansion(const TokenSequence *Seq, const OperatorSite &Site,
                    ArrayRef<Token> Receiver, ArrayRef<Token> Args,
                    SourceRange Range, ParsedPieces &Pieces,
                    SmallVectorImpl<ParsedRun> &Runs);
  /// Parses \p Expansion (operatorExpansion()), the result of the operator
  /// macro \p Macro selected at \p OpLoc, and returns the one token that
  /// stands for the parenthesized expression in the token stream.
  Token parsedOperatorExpansion(const FunctionDecl *Macro, SourceLocation OpLoc,
                                ArrayRef<Token> Expansion,
                                ArrayRef<ParsedRun> Runs);
  /// Parses \p Toks, what the operator macro \p Macro selected at \p OpLoc
  /// returned, where the parser is (ParseTokenInjection.cpp).
  ExprResult parseOperatorExpansion(const FunctionDecl *Macro,
                                    SourceLocation OpLoc, ArrayRef<Token> Toks,
                                    ArrayRef<ParsedRun> Runs);

  /// The bracketed arguments of a macro call (also of a decorator macro),
  /// from the opening bracket, the current token, on: appends the tokens
  /// up to the matching closing bracket, which becomes the current token,
  /// to \p Args. (), [] and {} must balance: returns false after a
  /// mismatched bracket (diagnosed). An argument that is not closed takes
  /// the rest of the input (diagnosed, \p Unterminated); the end of the
  /// input is then the current token (ParseMacroCall.cpp).
  bool parseMacroArguments(SmallVectorImpl<Token> &Args, bool &Unterminated);

  /// Parses \p Toks where the parser is (its scope and Sema state), as one
  /// expression into \p One, or as an expression-list (possibly empty) into
  /// \p List if it is not null; the tokens must be used up. Returns false
  /// after an error (ParseMacroCall.cpp).
  /// \p Runs: the parse cache in \p Toks (prepareInjectedTokens());
  /// \p Starts receives the location of the first token of each expression
  /// of the list.
  bool parseInPlace(ArrayRef<Token> Toks, SourceLocation Loc, ExprResult *One,
                    SmallVectorImpl<Expr *> *List,
                    ArrayRef<ParsedRun> Runs = {},
                    SmallVectorImpl<SourceLocation> *Starts = nullptr);

  /// The call that onExpressionStatement() has chosen as the statement macro
  /// (ParseMacroCall.cpp).
  struct StatementCall;

  /// Logs \p Toks, injected tokens about to be prepared for the parser, for
  /// the receiver tokens of macro calls (ParseMacroCall.cpp); called by
  /// prepareInjectedTokens(). The log entry is the last of InjectedLog.
  void logInjectedTokens(ArrayRef<Token> Toks);

  /// The receiver tokens of a call whose receiver starts with the token at
  /// \p Start and ends before the '.' or '->' at \p Op: the tokens as
  /// written from \p Start; a receiver that starts inside an expansion takes
  /// the rest of the expansion and goes on after the call that produced it
  /// False if they cannot be found (ParseMacroCall.cpp).
  bool getReceiverTokens(SourceLocation Start, SourceLocation Op,
                         SmallVectorImpl<Token> &Out) const;
  /// The tokens as written from the token at \p First to the token at
  /// \p Last, both included, in the layers getReceiverTokens walks (the
  /// pristine injected tokens: entity and value tokens as such, before they
  /// are materialized). False if they cannot be found.
  bool getWrittenTokens(SourceLocation First, SourceLocation Last,
                        SmallVectorImpl<Token> &Out) const;
  /// The walk of getReceiverTokens and getWrittenTokens: from \p Start up to
  /// \p Stop, which is included if \p Inclusive.
  bool collectLayerTokens(SourceLocation Start, SourceLocation Stop,
                          bool Inclusive, SmallVectorImpl<Token> &Out) const;
  /// \p In with each entity token in the form the parser reads it
  /// (prepareInjectedTokens): a type name alone (an implied 'typename'
  /// before it dropped), anything else as '[: r :]' after the keyword it
  /// implies; the entity token itself is kept. Added members are
  /// hashed in this form (onAddedMemberDeclaration).
  void shapeEntityTokens(ArrayRef<Token> In, SmallVectorImpl<Token> &Out);
  /// The latest entry of InjectedLog with a token at \p Loc, if any: which
  /// injected token sequence the token comes from.
  std::optional<unsigned> getInjectedEntry(SourceLocation Loc) const;
  /// The entity token of the logged injected tokens at the location of
  /// \p Tok, a token the parser reads, if there is one: \p Tok is then part
  /// of its materialization (materializeBoundTokens) (ParseMacroCall.cpp).
  const Token *findInjectedEntityToken(const Token &Tok) const;

  /// trySpliceReceiverCall() after its quick test.
  bool spliceReceiverCall(ExprResult &LHS);
  /// In obj.name(...) whose obj depends on a template parameter, where name
  /// has macros declared without '!': an argument that is a type, which
  /// cannot wait for the instantiation as an expression. True if reported.
  bool diagnoseTypeArgument(const Token &Name, unsigned NameIdx);
  /// obj.name(...), the current token being the '.' or '->' and the name at
  /// lookahead \p NameIdx a macro declared without '!' (spec 3.10): tried as
  /// obj.name!(...) among those macros before the member. If one accepts the
  /// receiver and the arguments, as spliceReceiverCall(); otherwise the tokens
  /// are put back as written, the name no call again, and the result is false.
  bool splicePlainReceiverCall(ExprResult &LHS, PostfixStartScope &Scope,
                               unsigned NameIdx);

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
  /// Parses member declarations from the current token into \p Class, with
  /// the access \p AS until an access specifier changes it (the access at
  /// the end goes into \p Result). \p Complete: \p Class is complete, and
  /// each member is added before the next is parsed.
  void parseInjectedMembers(InjectedParseScope &IPS, CXXRecordDecl *Class,
                            AccessSpecifier AS, bool Complete,
                            InjectedResult &Result);
  /// Hands what the member-declaration \p G added to \p Class to the
  /// consumer, if it does not see it with the class.
  void handOverAddedMembers(const CXXRecordDecl *Class, bool Complete,
                            DeclGroupRef G);
  /// At a 'namespace' among injected members: diagnoses it and skips it.
  void skipInjectedNamespace();
  /// Parses the late-parsed parts collected in \p PC except the member
  /// function bodies, in the order of Parser::ParseCXXMemberSpecification;
  /// \p FinishMemberDecls: with the end of the member declarations before
  /// the member initializers.
  void parseLateDeclarationParts(Parser::ParsingClass &PC,
                                 bool FinishMemberDecls);
  /// Members injected into a complete class: a member-specification of
  /// their own, whose late-parsed parts are parsed at once.
  void injectIntoCompleteClass(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                               const InjectionContext &Ctx,
                               InjectedResult &Result);
  /// Members injected into the class being defined (an open class): their
  /// late-parsed parts are parsed with the class's.
  void injectIntoOpenClass(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                           const InjectionContext &Ctx, InjectedResult &Result);
  /// The ParsingClass that collects the late-parsed parts of the members
  /// injected into Ctx's open class; null (diagnosed) if they cannot be
  /// injected now.
  Parser::ParsingClass *latePartsCollector(InjectedParseScope &IPS,
                                           const InjectionContext &Ctx);
  /// In a well-formedness trial: parses the late-parsed parts that the
  /// trial's members added to \p PC (from \p LateBefore) now, and takes them
  /// out of \p PC.
  void parseTrialLateParts(Parser::ParsingClass &PC, size_t LateBefore,
                           CXXRecordDecl *Class);
  void parseDeclarationSeq(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                           const InjectionContext &Ctx,
                           bool ReachConsumerWithEnclosing);
  /// Declarations injected at Ctx's place: into a namespace from elsewhere,
  /// in its block in this module unit, as declarations at this point of the
  /// translation unit.
  void parseInjectedDeclarations(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                                 const InjectionContext &Ctx,
                                 bool ReachConsumerWithEnclosing);
  void parseExpression(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                       const InjectionContext &Ctx, InjectedResult &Result);
  /// Parses the tokens entered in \p IPS, what the operator macro \p Macro
  /// selected at \p OpLoc returned: on their own, as one expression that
  /// uses them up. Anything else is an error at the operator
  /// (ParseTokenInjection.cpp).
  ExprResult parseOperatorResult(InjectedParseScope &IPS,
                                 const FunctionDecl *Macro,
                                 SourceLocation OpLoc);
  void parseFunctionBody(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                         const InjectionContext &Ctx,
                         bool ReachConsumerWithEnclosing);
  /// InjectedPosition::Initializer for the non-static data member \p Field
  /// of a class template specialization: its default member
  /// initializer.
  void parseMemberInitializer(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                              const InjectionContext &Ctx, FieldDecl *Field);
  void parseInitializer(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                        const InjectionContext &Ctx,
                        bool ReachConsumerWithEnclosing);
  void parseMemInitializer(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                           const InjectionContext &Ctx, InjectedResult &Result);
  void parseExpressionList(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                           const InjectionContext &Ctx, InjectedResult &Result);
  void parseDecorators(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                       const InjectionContext &Ctx, InjectedResult &Result);
  void parseTypeId(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                   const InjectionContext &Ctx, InjectedResult &Result);
  void parseClassHead(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                      const InjectionContext &Ctx, InjectedResult &Result);
  void parseEnumerators(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                        const InjectionContext &Ctx, InjectedResult &Result);
  void parseStatementVariable(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                              const InjectionContext &Ctx,
                              InjectedResult &Result);
  void parseParameters(InjectedParseScope &IPS, ArrayRef<Token> Toks,
                       const InjectionContext &Ctx, InjectedResult &Result);

  /// Exports the namespaces from \p Target outward that an injected
  /// exported declaration made exported.
  void exportInjectedNamespaces(DeclContext *Target);

  /// The start of every injection of \p Seq at \p Site: returns false if
  /// there is nothing more to do (\p Seq is empty, or \p Target is a
  /// namespace, whose declarations the tokens are and have been parsed, or a
  /// class, which has been diagnosed); otherwise \p Toks are the tokens,
  /// relocated to the site.
  /// Parses \p Toks, queued in place by the consteval block \p Block, now
  /// rather than after the block: an injection into a namespace queued after
  /// them follows.
  void parseInPlaceNow(ConstevalBlockDecl *Block, ArrayRef<Token> Toks);
  /// After a consteval block in a template, which runs at each
  /// instantiation: in a function, makes the block's statement a placeholder
  /// that keeps the names visible here.
  void waitForInstantiation(ConstevalBlockDecl *Block, bool Paren);
  /// Takes what \p Block queued, in the order of the calls: returns the
  /// tokens to parse where it stands, and parses those queued for a
  /// namespace there now. \p Depth: the block's nesting in injected tokens;
  /// \p Paren: the block is (consteval { }).
  SmallVector<Token, 32> takeQueuedInjections(ConstevalBlockDecl *Block,
                                              unsigned Depth, bool Paren);
  bool beginInjection(
      Decl *Target, const TokenSequence *Seq, SourceRange Site,
      SmallVectorImpl<Token> &Toks,
      SrcMgr::ExpansionKind Kind = SrcMgr::ExpansionKind::Injection,
      unsigned Depth = 0, SourceLocation Call = SourceLocation());

  /// The variable of one at_runtime entry (emitAtRuntime); \p
  /// Specialization: the template specialization that queued it, or null.
  void emitAtRuntime(Decl *Namespace, const TokenSequence *Stmts,
                     SourceRange Site, const Decl *Specialization);
  /// The name of the variable of the at_runtime entry \p Stmts, queued in
  /// \p Specialization (or null).
  std::string atRuntimeEntryName(const TokenSequence *Stmts,
                                 const Decl *Specialization);

  /// The number of variables emitAtRuntime made (their names).
  unsigned AtRuntimeCount = 0;
  /// The entries of template specializations emitted so far, by
  /// specialization and tokens (the occurrence in their names).
  llvm::StringMap<unsigned> AtRuntimeSpecializationEntries;
  /// The name of the variable emitAtRuntime is parsing.
  IdentifierInfo *AtRuntimeVariable = nullptr;
  /// The static blocks of each class, namespace or function so far (their
  /// variables' names: the same in each translation unit for a class).
  llvm::DenseMap<const DeclContext *, unsigned> StaticBlockCounts;
  /// What defineInBlock parsed, for the block statement being parsed.
  SmallVector<Stmt *, 4> BlockStatements;
  /// The name of the function of the static block being parsed in a class.
  IdentifierInfo *StaticBlockFunction = nullptr;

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
  /// The current token, a keyword that may name a macro, is the
  /// name of a call if '!' and an opening bracket follow, whatever the
  /// tokens come from (the lexer decides it only for the characters of a
  /// file and the tokens of a macro or a token stream).
  void convertKeywordMacroName();
  /// trySpliceMacroCall at a token that is not a name: a keyword that names
  /// a macro (the preprocessor makes the keyword of a call written in a file
  /// an identifier; until such a macro is declared, the call of one in other
  /// tokens is no valid call).
  bool spliceKeywordMacroCall(MacroCallSite Site);

  /// '( consteval { ... } )' at the current token. The block runs
  /// now, and the whole construct, brackets included, is replaced by the
  /// tokens it queued (ParseMacroCall.cpp), in a template too: it runs at
  /// the definition, once.
  bool spliceConstevalBlock(MacroCallSite Site);
  /// spliceConstevalBlock is parsing the block: onAfterConstevalBlock leaves
  /// what it queued in ParenBlockTokens.
  bool InParenBlock = false;
  /// The 'consteval' of the innermost (consteval { }) whose block is being
  /// parsed or run: is_well_formed there checks an expression.
  SourceLocation ParenBlockLoc;
  /// A block in a substatement whose statements, in braces, follow it
  /// (onAfterConstevalBlock): onStatementEnd parses them as its compound
  /// statement.
  Decl *SubstatementBlock = nullptr;
  /// Adds to \p Toks, unless \p Site is a declaration, an invalid
  /// expression for a '(consteval { })' at \p Start that was diagnosed.
  void addErrorPlaceholder(MacroCallSite Site, SourceLocation Start,
                           SmallVectorImpl<Token> &Toks);
  SmallVector<Token, 32> ParenBlockTokens;

public:
  /// The parser is at the class-name of a base-specifier: the class body is
  /// not entered yet (a call there forms part of the declaration).
  bool InBaseSpecifier = false;

private:

  /// The test hook __ti_test_splice!(tokens) (-fti-test-hooks): a macro that
  /// expands to its argument tokens. A second evaluation of one call, which
  /// only a splice lost by a backtrack can cause, is an error.
  bool spliceTestMacroCall();

  /// A raw-token macro call [::] nested-name-specifier_opt name!(...),
  /// name![...] or name!{...} (-fproc-macro): evaluated through
  /// SemaTokenInjection::ActOnMacroCall and spliced; name! without a bracket
  /// is name!() if the name is a macro's, and a token sequence variable
  /// name! is replaced by its value. At the start of a
  /// statement, declaration or member-declaration a ';' right after the call
  /// goes with it if the expansion ends with ';'. An erroneous call becomes an
  /// invalid expression where one can stand, and nothing elsewhere.
  bool spliceRawMacroCall(MacroCallSite Site);

  /// -fti-splice-stress: a run of tokens from the current one is replaced by
  /// itself, once per location of its first token. The run is an identifier
  /// or a nested-name-specifier annotation followed by an identifier, and
  /// then any '::', '.' or '->' followed by an identifier, like the receiver
  /// of a call obj.m!(...), which is spliced from its start: so the
  /// stress also covers runs of several tokens, and runs that the token cache
  /// holds annotated but its unannotated backtrack copies do not.
  bool spliceStressRun();

  /// Replaces the tokens from \p Begin to the current token by \p Expansion
  /// and consumes the current token.
  void spliceTokens(Preprocessor::CurrentTokenMark Begin,
                    ArrayRef<Token> Expansion);

  static bool receiverSitesActive(const LangOptions &LangOpts) {
    return LangOpts.ProcMacro || LangOpts.TokenInjection;
  }

  static bool spliceSitesActive(const LangOptions &LangOpts) {
    return LangOpts.TokenInjectionTestHooks || LangOpts.TokenSpliceStress ||
           LangOpts.ProcMacro || LangOpts.TokenInjection;
  }

  Parser &P;
  /// The innermost nested parse of injected tokens, if any.
  InjectedParseScope *InnermostParse = nullptr;
  /// The bodies read at their definition as if at the
  /// instantiation (storeTemplateBody), innermost last.
  struct AsIfBody {
    CachedTokens Toks;
    InjectionSite Site;
    /// The parse it is read in: a name in a nested parse is not its own.
    InjectedParseScope *Parse;
    bool Dropped = false;
    bool WasSuppressed = false;
  };
  SmallVector<std::unique_ptr<AsIfBody>, 2> AsIfBodies;
  /// Goes past the marker of the innermost as-if body; returns it if its
  /// read was dropped.
  std::unique_ptr<AsIfBody> endAsIfBody();
  /// IsWellFormed: the next nested parse ends its tokens with a cut-off
  /// token (InjectedParseScope::enterTokens), and sets CutOffParse.
  bool PendingCutOff = false;
  /// IsWellFormed: the parse whose tokens end with the cut-off token; the
  /// eof that cutOffParsing() makes of it carries this parse as its data.
  const InjectedParseScope *CutOffParse = nullptr;
  /// IsWellFormed is parsing: declarations do not reach the consumer.
  bool CheckingWellFormed = false;
  /// trialLateClass().
  const CXXRecordDecl *TrialLateClass = nullptr;
  /// While finishInjectedClass parses the bodies of the members injected
  /// into a specialization: the specialization and the site of the
  /// injection.
  const CXXRecordDecl *KeepBodiesOf = nullptr;
  const InjectionSite *KeepBodiesSite = nullptr;
  /// A trial's parse reached its cut-off token where the next declaration,
  /// member or statement would start (InjectedParseScope::parseItems).
  bool CutOffAtBoundary = false;
  /// The open sessions of well-formedness trials, innermost last.
  struct TrialSession;
  SmallVector<std::unique_ptr<TrialSession>, 1> TrialSessions;
  /// The tokens of a trial: those queued for its place before (\p Before),
  /// then \p Seq, each relocated at \p Depth.
  SmallVector<Token, 64> trialTokens(ArrayRef<sema::PendingInjection> Before,
                                     const TokenSequence *Seq, SourceRange Site,
                                     unsigned Depth);
  /// Parses a trial's \p Toks at its place, as members of an open class or
  /// as statements or declarations; \p InKeptBody: into a kept body read at
  /// an instantiation.
  void parseTrialTokens(TrialSession &T, ArrayRef<Token> Toks,
                        const InjectionContext &Ctx, bool InKeptBody);
  /// Ends a trial's parse and restores the context and function scopes of
  /// the session's start; whether the parse was left open at its cut-off.
  bool endTrial(TrialSession &T);

  /// ParseMacroCall.cpp: a qualified call of a macro declared
  /// without '!' at a splice site.
  bool splicePlainMacroCall(MacroCallSite Site);
  /// Whether a qualified name of macros declared without '!' is at the
  /// current token; its qualifier is then annotated.
  bool qualifiedPlainMacroAhead();
  /// The bracketed group at the current token after such a name, if any,
  /// into \p Args, brackets included; whether it was read whole (its ')' is
  /// the current token, at \p End).
  bool parsePlainCallArguments(SmallVectorImpl<Token> &Args,
                               SourceLocation &End, bool &Unterminated);
  /// Lexes the bracketed group after \p Name, a use of a macro declared
  /// without '!', into \p Args; at the end of the file (diagnosed) \p After
  /// is the eof and the result false.
  bool lexPlainMacroArguments(const Token &Name, SmallVectorImpl<Token> &Args,
                              std::optional<Token> &After);
  /// The tokens the call of \p Macro named by \p Name with \p Args gives
  /// (what it queued, then its result; its own name not expanded again);
  /// false after an error.
  bool expandPlainCall(FunctionDecl *Macro, const Token &Name,
                       ArrayRef<Token> Args, SourceRange Site,
                       SmallVectorImpl<Token> &Out,
                       const ConstevalBlockDecl **BlockOut = nullptr);
  /// Expands the uses of macros declared without '!' in tokens that are
  /// spliced into the stream (which the preprocessor does not see again).
  void expandPlainMacrosIn(SmallVectorImpl<Token> &Toks);
  /// expandPlainMacro is reading arguments: nothing is expanded.
  bool CollectingPlainArgs = false;

public:
  /// ParseMacroCall.cpp: the tokens after a consteval block or a
  /// macro call while it is evaluated. AtCurrent: the parser's current token
  /// is the first of them (after a block); AfterCurrent: the token after it
  /// (the current token ends the call); Lexer: the preprocessor's next token
  /// (a macro without '!', expanded as it is lexed).
  enum class InputMode { AtCurrent, AfterCurrent, Lexer };
  struct InputSession {
    unsigned Id;
    InputMode Mode;
    /// Parser modes: the parser's current token when it opened.
    SourceLocation Current;
    /// The evaluation it belongs to: the first that asks for it.
    InjectionSource Source;
    bool Bound = false;
    /// The tokens read so far; the end's (a closing bracket or the end of
    /// the file) is the last once End is set.
    SmallVector<Token, 8> Read;
    std::optional<unsigned> End;
    unsigned Depth = 0;
    /// What queue_resume_at removed, once taken (takeInputSkip).
    unsigned Skipped = 0;
    /// At the end of tokens parsed after their class (pushLateInputEnd):
    /// the index of the token after them, which the class's parse has read
    /// (Read holds it if it is known); nothing past it can be read.
    std::optional<unsigned> Tail;
    /// The call is in a copy of a pack expansion's pattern: its
    /// input ends where the copy ends (PackCopyEnds).
    bool InCopy = false;
  };
  /// While a default member initializer is parsed after its class: the
  /// artificial end of its tokens (\p EofData) and the token after them
  /// as written (tok::unknown if none), the end of its input (what
  /// queue_resume_at may skip to).
  void pushLateInputEnd(const void *EofData, const Token &After) {
    LateInputEnds.push_back({EofData, After});
  }
  void popLateInputEnd() { LateInputEnds.pop_back(); }
  /// Opens a session for the evaluation that follows.
  /// \p Call: where the call (or block) is, if not at the current token.
  void beginInput(InputMode Mode, SourceLocation Call = SourceLocation());
  /// Closes the innermost session: the number of its tokens that
  /// queue_resume_at of \p Block (the block evaluated, null if none) asks
  /// to remove, and the session.
  std::pair<unsigned, InputSession> endInput(const ConstevalBlockDecl *Block);
  /// After a parser session: expands the uses of macros without '!' among
  /// its tokens that stay (they were read ahead without expansion).
  void expandPeekedPlainMacros(const InputSession &S, unsigned Skip);
  /// The number of tokens queue_resume_at of \p Block asks to remove from
  /// the innermost session, now (onAfterConstevalBlock).
  unsigned takeInputSkip(const ConstevalBlockDecl *Block);

private:
  SmallVector<InputSession, 2> InputSessions;
  unsigned NextInputSession = 1;
  SmallVector<std::pair<const void *, Token>, 1> LateInputEnds;
  /// The tokens of the copies expandPackPatterns has made (each
  /// has a location of its own), and the tokens that end a copy (a comma or
  /// an operator between copies, the token after the last).
  llvm::DenseSet<SourceLocation> PackCopyTokens;
  llvm::DenseSet<SourceLocation> PackCopyEnds;
  /// The function body read at an instantiation whose packs are expanded a
  /// statement at a time: the locations of its tokens, and of those already
  /// expanded (a copy has the locations of its pattern).
  struct PackStatementBody {
    llvm::DenseSet<SourceLocation> Body, Expanded;
  };
  PackStatementBody *PackStatements = nullptr;
  /// The class body of a kept member list read at an instantiation: the
  /// kept bases \p Bases, then \p Toks in \p Braces, with the pack
  /// expansions outside member function bodies expanded; the tokens of
  /// those bodies go into \p Packs, whose packs are expanded as each
  /// statement is read.
  SmallVector<Token, 64> classBodyWithPacksExpanded(ArrayRef<Token> Bases,
                                                    ArrayRef<Token> Toks,
                                                    SourceRange Braces,
                                                    PackStatementBody &Packs);
  /// Reads the session's tokens up to \p Offset; false if they cannot be
  /// read (the parser has moved).
  bool fillInput(InputSession &S, unsigned Offset);

  /// Whether trySpliceMacroCall() can splice.
  const bool SpliceSitesActive = spliceSitesActive(P.getLangOpts());
  /// While expandPackPatterns walks a body: its macro calls are tokens.
  bool NoSplice = false;
  /// The calls of __ti_test_splice evaluated so far.
  llvm::DenseSet<SourceLocation> EvaluatedTestCalls;
  /// The starts of the runs replaced by -fti-splice-stress so far.
  llvm::DenseSet<SourceLocation> StressedRuns;

  /// \name Receiver macro calls
  ///@{
  /// Whether PostfixStartScope and trySpliceReceiverCall() are active.
  const bool ReceiverSitesActive = receiverSitesActive(P.getLangOpts());
  /// Whether InjectedLog is kept: for receivers, and for the content tags
  /// of added members (MemberDeclarationScope), which hash the pristine
  /// tokens.
  const bool LogInjected =
      ReceiverSitesActive || P.getLangOpts().TokenInjection;
  /// The innermost registered postfix-expression start, if any.
  PostfixStartScope *InnermostPostfixStart = nullptr;
  /// The start of the last cast-expression whose parse has ended.
  std::optional<OperandStart> LastCastStart;
  /// The annot_ti_parsed_operand token that the parsed expression beginning
  /// at a location stands for, by that location (beginsAt()).
  llvm::DenseMap<SourceLocation::UIntTy, SourceLocation> ParsedOperandStarts;
  /// The one result of each macro call (a call runs once where it
  /// stands; a later read of it, such as the expansion of the analyzed
  /// arguments of an outer call or of a receiver, uses that result). A call
  /// is identified by where it is written: the locations of its name and its
  /// end (the tokens of a call inserted into an expansion keep their
  /// locations, except for its copies: separateCopies()), its argument and
  /// receiver tokens, and, in a template, the instantiation and the element
  /// of a pack expansion a copy is read for (each copy of the pattern is
  /// read on its own; its tokens may keep their locations). The
  /// result is the tokens it returned (none after a diagnostic), what it queued
  /// at the call, what queue_resume_at skipped and the locations its copies
  /// were given.
  struct MacroCallResult {
    const Decl *Instantiation;
    UnsignedOrNone PackIndex;
    SmallVector<Token, 8> Args;
    SmallVector<Token, 4> Receiver;
    unsigned Skip;
    SmallVector<std::pair<const TokenSequence *, SourceRange>, 1> Queued;
    const TokenSequence *Tokens;
    bool IsExpression;
    SmallVector<SourceLocation, 0> CopyLocs;
  };
  llvm::DenseMap<std::pair<SourceLocation::UIntTy, SourceLocation::UIntTy>,
                 SmallVector<MacroCallResult, 1>>
      MacroCallResults;
  /// How many reads of arguments for their types are going on, and
  /// whether diagnostics were suppressed before the outermost: a call in
  /// such a read runs there for good, with its diagnostics.
  unsigned TypeReads = 0;
  bool SuppressedBeforeTypeReads = false;

  /// Replaces the macro calls in \p Toks, an argument at a position
  /// with a written type, a receiver or an operand of an operator macro, that
  /// were analyzed where they are written, by their results (the analysis ran
  /// them; each runs once), and the calls in those results the same way, until
  /// no call is left. The calls are found by their form, not by parsing the
  /// tokens; each is at an expression site. \p Loc: where the tokens are.
  void expandCallsIn(SmallVectorImpl<Token> &Toks, SourceLocation Loc);
  /// A call that the result of the call at \p Site holds twice is
  /// two calls. Each token of \p Toks (relocated already) that occurs in it
  /// again gets a location of its own there, spelled where the first is, so
  /// that the calls in the copies are told apart; \p Given, from the
  /// call's earlier run, makes a read of the same result again give its
  /// copies the same locations. The locations given are appended to
  /// \p Made.
  void separateCopies(MutableArrayRef<Token> Toks, SourceRange Site,
                      ArrayRef<SourceLocation> Given,
                      SmallVectorImpl<SourceLocation> &Made);
  /// Where the parser found the receiver of each receiver call it ran to
  /// begin (the postfix-expression before the call's '.' or '->'), by the
  /// location of the '.' or '->': expandCallsIn() replaces the same tokens.
  llvm::DenseMap<SourceLocation::UIntTy, SourceLocation> ReceiverStarts;
  /// The nesting of macro expansion and injection at \p Loc (deeper
  /// than -fexpansion-depth is an error): the macro-call expansions
  /// and injections \p Loc is in, where the tokens of an injection from a
  /// consteval block count at the depth of the block (InjectionDepths).
  unsigned nestingDepth(SourceLocation Loc) const;
  /// The depth of the tokens a consteval block injected, by the FileID of
  /// their relocation (relocateInjectedTokens puts them at the call of
  /// queue_injection, which is not inside the block).
  llvm::DenseMap<FileID, unsigned> InjectionDepths;
  /// The macro declared without '!' whose expansion the tokens of a FileID
  /// are (expandPlainCall).
  llvm::DenseMap<FileID, const IdentifierInfo *> PlainExpansions;
  using PlainMacroNames = llvm::SmallPtrSet<const IdentifierInfo *, 4>;
  /// Records \p Own, the relocated tokens that the macro declared without
  /// '!' named \p Name at \p NameLoc returned, as its expansion. Returns the
  /// macros that are not calls again in them, as in C: the macro, and those
  /// whose expansion its call is in.
  PlainMacroNames notePlainExpansion(const IdentifierInfo *Name,
                                     SourceLocation NameLoc,
                                     ArrayRef<Token> Own);
  /// Marks the uses of \p Macros in \p Toks as not to be expanded.
  static void disablePlainMacros(MutableArrayRef<Token> Toks,
                                 const PlainMacroNames &Macros);
  /// Appends the parser's current token to the tokens of a call's arguments:
  /// a token of the parse cache gives the tokens it stands for, and a
  /// materialized entity token (\p EntityLoc: the last one given) the
  /// entity token.
  void appendArgumentToken(SmallVectorImpl<Token> &Out,
                           SourceLocation &EntityLoc);
  /// Parses the arguments \p Toks of a call where it is, as an
  /// expression-list, up to \p Limit arguments, into \p Out; \p RestBegin: the
  /// index of the comma after the last of them if more follow (they are not
  /// parsed), else Toks.size(). False if they are not such a list.
  bool parseArgumentsInPlace(ArrayRef<Token> Toks, SourceLocation Loc,
                             unsigned Limit, SmallVectorImpl<Expr *> &Out,
                             size_t &RestBegin);
  /// \p Toks parsed as an expression only for its type (diagnostics
  /// suppressed); an error if they are none.
  ExprResult parseForType(ArrayRef<Token> Toks, SourceLocation Loc);
  /// Makes \p Toks the parser's input where it is (as parseInPlace() does)
  /// and calls \p Step until the parser has read them all.
  void scanInPlace(ArrayRef<Token> Toks, SourceLocation Loc,
                   llvm::function_ref<void()> Step);
  /// The statement macro call of the innermost expression statement being
  /// classified by onExpressionStatement(), if any.
  StatementCall *InnermostStatementCall = nullptr;
  /// One token sequence that the parser has read (logInjectedTokens()): its
  /// tokens as given, and, for a macro expansion, the last token of the
  /// tokens it replaced (the stream goes on after it).
  struct InjectedTokens {
    SmallVector<Token, 0> Tokens;
    SourceLocation ReplacedEnd;
    /// With -fdump-lang-class-final: who made them and where
    /// (TokenInjectionDump::originOf).
    std::string DumpWho;
    SourceLocation DumpWhere;
    /// TokenInjectionDump::Origin::Kind and Decorator.
    unsigned char DumpKind = 0;
    std::string DumpDecorator;
    /// Written tokens read again: a kept member list of a class template,
    /// whose members are written members, not added ones.
    bool Written = false;
  };
  /// The injected token sequences, in the order they were read; the source
  /// tokens are those of Sema's TokenRecorder.
  SmallVector<InjectedTokens, 0> InjectedLog;
  /// The entries of InjectedLog and the index in each of the logged tokens
  /// with a location, in the order they were logged. A token of an expansion
  /// that kept its location (an argument of the call) is in the expansion and
  /// in the layer the call was in.
  llvm::DenseMap<SourceLocation::UIntTy,
                 SmallVector<std::pair<unsigned, unsigned>, 1>>
      InjectedTokenIndex;
  ///@}

  /// The innermost MemberDeclarationScope that records, if any.
  MemberDeclarationScope *InnermostMemberDeclaration = nullptr;

  /// \name Decorators (ParseDecorator.cpp)
  ///@{
  /// The decorated declaration being parsed whose decorators are visible.
  DecoratedDeclaration *PendingDecorated = nullptr;
  /// Parses one decorator, the current token being its '@', and appends it
  /// to \p Out: one entry, or two for a decorator macro (its function and
  /// a token sequence literal of its arguments, see TIDecorators). Returns
  /// false after an error (the decorator is skipped). \p OnParameter: of a
  /// parameter-declaration (CurParameter says where a rewrite is allowed).
  bool parseDecorator(SmallVectorImpl<Expr *> &Out, bool OnParameter = false);
  /// How a parameter-declaration is rewritten by a decorator that takes
  /// tokens or a macro: as it is parsed, for each specialization of the
  /// template it is in, or not at all, on a parameter of a function template
  /// (deduction uses the template's parameters).
  enum class ParameterRewrite { Now, PerSpecialization, OfTemplate };
  /// The parameter whose decorators are being parsed.
  struct ParameterSite {
    Declarator &Function;
    ParameterRewrites &Rewrites;
    ParameterRewrite Mode;
    /// A macro is called on the parameter (expanded now, or kept with the
    /// parameter-declaration for each specialization).
    bool Macro = false;
  };
  ParameterSite *CurParameter = nullptr;
  /// Whether the function or lambda \p Function, whose parameters are
  /// being parsed, is a template: explicit template parameters, or a
  /// parameter declared with 'auto' so far.
  bool declaresTemplate(const Declarator &Function);
  ParameterRewrite parameterRewriteMode(const Declarator &Function);
  /// Whether the decorator at \p At (a macro: \p ByMacro) may rewrite the
  /// current parameter now; an error otherwise.
  bool canRewriteParameter(SourceLocation At, bool ByMacro);
  void diagnoseParameterRewriteOfTemplate(Declarator &Function,
                                          SourceLocation At, bool ByMacro);
  /// Consumes the tokens of the parameter-declaration at the current token,
  /// up to the ',' or ')' that ends it (the extent Clang finds for a
  /// default argument).
  void collectParameterTokens(SmallVectorImpl<Token> &Out);
  /// Whether the written rewritten parameters of \p Function are kept for
  /// its definition outside the class (TIWrittenParameters): a member
  /// function's declaration, in its class or outside it.
  static bool keepsWrittenParameters(const Declarator &Function);
  /// Adds the parameter-declaration \p Written, as written, to those of
  /// \p Rewrites.
  static void appendWrittenParameter(ParameterRewrites &Rewrites,
                                     ArrayRef<Token> Written);
  /// Reads the parameter-declaration at the current token, from its first
  /// decorator, into \p Out, and puts it back to be parsed.
  void readWrittenParameter(SmallVectorImpl<Token> &Out);
  /// Consumes the body of the function definition at the current token, its
  /// ctor-initializer and handlers included, into \p Body; false (the error
  /// reported, the declaration skipped) if its prologue is malformed.
  bool storeFunctionBody(CachedTokens &Body);
  /// A member function of a class template defined outside the class, whose
  /// parameters are rewritten for each specialization: its body as written is
  /// kept (keepWrittenBody) and \p Body holds the template's own. Input if
  /// \p FnDecl is not one.
  BodyAction keepOutOfClassBody(Decl *FnDecl, CachedTokens &Body);
  /// Runs the decorators \p Work, which take tokens, on the tokens of the
  /// parameter-declaration at the current token and puts what they give in
  /// its place. A decorator that takes a reflection, brought in by then(),
  /// joins \p Out.
  void rewriteParameter(SmallVectorImpl<Expr *> &Work,
                        ParameterDecorators &Out);
  /// In a class template: keeps \p Work and the tokens of the
  /// parameter-declaration at the current token in \p Out, for each
  /// specialization, and leaves the tokens to be parsed as written.
  void keepParameterTokens(ArrayRef<Expr *> Work, ParameterDecorators &Out);
  /// A decorator after '@' that is not parenthesized: \p Stop is set after
  /// an error that has been dealt with.
  ExprResult parseNamedDecorator(bool &Stop);
  /// The macro call after an '@' at the current token, written
  /// name!(...) or, the '!' left out, name(...), name{...}, name[...] or
  /// name alone: expanded and spliced in front of the declaration. False if
  /// the name after the '@' denotes no macro (nothing consumed).
  bool spliceDecoratorMacro();
  /// Whether a macro call follows the '@' just consumed, in either form.
  bool decoratorMacroAhead();
  /// Consumes the macro call after the '@' just consumed, without expanding
  /// it.
  void skipDecoratorMacro();
  /// Whether the name at the current token, written without '!', denotes
  /// macros. A nested-name-specifier before it becomes its annotation token.
  bool namesDecoratorMacro();
  /// Runs the decorators of \p D that take a token sequence on
  /// the tokens of the declaration, which begin at the current token, and
  /// puts the tokens they leave in its place. False if there are none.
  bool runTokenDecorators(DecoratedDeclaration &D);
  /// The decorators of a declaration that take its tokens, in the order
  /// they run (Work), with the index among the decorators written of the one
  /// each stands for (WorkAt, and InfoAt for those that take the entity).
  struct TokenDecoratorQueue {
    SmallVector<Expr *, 2> Work;
    SmallVector<unsigned, 2> WorkAt, InfoAt;
  };
  /// Applies \p Ops, the result of the token decorator \p I of \p Q, to the
  /// tokens \p Toks of \p D: a replacement (\p Replaced), a discard
  /// (\p Discarded), decorators brought in by then() (queued after it) and
  /// operations for the entity (D.PreOps).
  void applyTokenOperations(DecoratedDeclaration &D,
                            ArrayRef<SemaDecorator::Operation> Ops,
                            TokenDecoratorQueue &Q, unsigned I,
                            SmallVectorImpl<Token> &Toks, bool &Replaced,
                            bool &Discarded);
  /// Consumes the tokens of the declaration that begins at the current
  /// token into \p Out: up to its ';', or to the '}' that ends a function
  /// body, a namespace or a linkage specification, pairing brackets.
  /// \p InStatement: of a statement place (DecoratorSite::Statement), up to
  /// the ';', ')' or ':' that ends it there, without it.
  void collectDeclarationTokens(SmallVectorImpl<Token> &Out,
                                bool InStatement = false);
  /// The number of tokens from the current one that are `export` or
  /// `extern "string"` not followed by '{' (DecoratedDeclaration::Prefix).
  unsigned linkagePrefixLength();
  /// Takes the pending decorators for \p Entity and runs them. Unless
  /// \p RecordTokens is false (the caller recorded them), the declaration as
  /// written so far, up to the current token, is recorded first
  /// (declaration_tokens_of).
  /// \p InitializerPending: \p Entity is a variable whose initializer is
  /// still to be parsed (SemaDecorator::RunContext). Afterwards, the default
  /// arguments of a function that waited for the decorators are parsed.
  void takeAndRunDecorators(DecoratedDeclaration &D, Decl *Entity,
                            bool RecordTokens = true,
                            bool InitializerPending = false);
  /// Whether the decorators of \p D run on each specialization of
  /// \p Entity. When they run once on a friend function, \p Entity becomes
  /// the declaration before it (also into \p DeclaredBefore), or
  /// \p OnceFriend is that friend.
  bool runsPerSpecialization(const DecoratedDeclaration &D, Decl *&Entity,
                             FunctionDecl *&OnceFriend, Decl *&DeclaredBefore);
  /// Whether the decorators of \p D, on the local declaration \p Owner in
  /// a body read for a specialization, were substituted with the arguments
  /// known: they then run once, where the body is read.
  bool substituteKnownDecorators(DecoratedDeclaration &D, Decl *Owner);
  /// Parses the default arguments of the function \p Entity declared by
  /// \p D that waited for its decorators: those written, or those
  /// std::meta::set_initializer gave.
  void parseDeferredDefaultArguments(DecoratedDeclaration &D, Decl *Entity);
  /// Parses the default arguments of the function or function template
  /// \p Entity: for each parameter the one in \p Deferred, or the one
  /// std::meta::set_initializer gave.
  void parseDefaultArguments(Decl *Entity, DeferredDefaultArguments &Deferred);
  /// The default arguments of decorated parameters whose function is not
  /// declared yet (deferParameterDefaultArgument).
  DeferredDefaultArguments ParameterDefaultArgs;
  /// For each variable whose initializer onInitializerStart entered, the
  /// number of errors before it.
  SmallVector<unsigned, 2> InitializerErrors;
  /// Records the tokens of the decorated declaration \p D parsed so far
  /// (before the current token) as the declaration of its entity \p Entity
  /// (TokenRecorder::Part::Declaration).
  void recordDeclarationTokens(const DecoratedDeclaration &D,
                               const Decl *Entity);
  /// The entity, if any, that the declaration \p D added to its scope.
  Decl *findDecoratedEntity(const DecoratedDeclaration &D) const;
  /// std::meta::replace: at the end of the decorated
  /// declaration whose entity was replaced, parses the tokens of \p R in
  /// its place, as if written after it; their first declaration takes \p R
  /// (PendingReplacement).
  /// \p Prefix (DecoratedDeclaration::Prefix) is put back before them, and
  /// \p Suffix after the first declaration. \p InStatement: the declaration
  /// of a statement place, which ends at ';', ')' or ':'.
  void parseReplacement(std::unique_ptr<SemaDecorator::Replacement> R,
                        ArrayRef<Token> Prefix = {}, ArrayRef<Token> Suffix = {},
                        bool InStatement = false);
  /// The replacement whose tokens are being parsed until their first
  /// declaration takes it.
  std::unique_ptr<SemaDecorator::Replacement> PendingReplacement;
  /// Where the first declaration of its tokens begins.
  SourceLocation PendingReplacementAt;
  /// The prefix put back before it: a declaration does not begin there.
  SmallVector<SourceLocation, 3> PendingReplacementPrefix;
  ///@}
  /// The consteval block in a function template (a dependent function
  /// context) that has just been parsed, and the site at it, for
  /// onStatementEnd: its statement becomes the placeholder of what it
  /// injects at instantiation.
  Decl *PlaceholderBlock = nullptr;
  InjectionSite PlaceholderSite;
};

} // namespace clang

#endif // LLVM_CLANG_PARSE_TOKENINJECTIONPARSER_H
