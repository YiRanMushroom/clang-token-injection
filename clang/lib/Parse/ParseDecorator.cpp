//===--- ParseDecorator.cpp - Decorators @d (token injection) -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The parser side of decorators '@d1 @d2 ... declaration' (see
// TokenInjectionParser.h): their grammar, which declaration takes them, and
// when they run. Sema runs them (SemaDecorator.cpp).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/TokenRecorder.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Parse/RAIIObjectsForParser.h"
#include "clang/Parse/TokenInjectionParser.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/ScopeInfo.h"
#include "clang/Sema/SemaDecorator.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/Support/SaveAndRestore.h"

using namespace clang;

//===----------------------------------------------------------------------===//
// Grammar
//===----------------------------------------------------------------------===//

/// Whether the current token can follow a decorator: another decorator, an
/// attribute-specifier, the start of a declaration, or the end of the
/// expansion of a decorator macro.
static bool canFollowDecorator(Parser &P, const Token &Tok,
                               const Token &Next) {
  if (Tok.isAnnotation() ||
      Tok.isOneOf(tok::identifier, tok::at, tok::coloncolon, tok::tilde,
                  tok::semi, tok::eof, tok::kw___declspec, tok::kw___attribute))
    return true;
  if (Tok.is(tok::l_square))
    return Next.is(tok::l_square);
  if (const IdentifierInfo *II = Tok.getIdentifierInfo())
    return II->isKeyword(P.getLangOpts());
  return false;
}

/// Skips the rest of a malformed decorator: up to the next '@', ';', or a
/// keyword or name at bracket depth 0 that may begin a declaration.
static void skipBadDecorator(Parser &P, Token &Tok) {
  while (!Tok.isOneOf(tok::eof, tok::at, tok::semi, tok::r_brace)) {
    if (Tok.isOneOf(tok::l_paren, tok::l_square, tok::l_brace)) {
      tok::TokenKind Close = Tok.is(tok::l_paren)    ? tok::r_paren
                             : Tok.is(tok::l_square) ? tok::r_square
                                                     : tok::r_brace;
      P.ConsumeAnyToken();
      P.SkipUntil(Close);
      continue;
    }
    // An annotation (a name the failed parse already looked up) is skipped.
    if (!Tok.isAnnotation())
      if (const IdentifierInfo *II = Tok.getIdentifierInfo())
        if (II->isKeyword(P.getLangOpts()))
          return;
    P.ConsumeAnyToken();
  }
}

bool TokenInjectionParser::attributesThenDecorator() {
  if (!P.getLangOpts().Decorators ||
      !P.Tok.isOneOf(tok::kw___attribute, tok::kw___declspec))
    return false;
  // kw ( ... ) repeated, the parentheses balanced, then '@'.
  unsigned N = 0;
  while (true) {
    const Token &T = N ? P.GetLookAheadToken(N) : P.Tok;
    if (!T.isOneOf(tok::kw___attribute, tok::kw___declspec))
      return T.is(tok::at);
    if (P.GetLookAheadToken(N + 1).isNot(tok::l_paren))
      return false;
    N += 2;
    for (unsigned Depth = 1; Depth; ++N) {
      const Token &U = P.GetLookAheadToken(N);
      if (U.is(tok::eof))
        return false;
      if (U.is(tok::l_paren))
        ++Depth;
      else if (U.is(tok::r_paren))
        --Depth;
    }
  }
}

ExprResult TokenInjectionParser::parseNamedDecorator(bool &Stop) {
  Token &Tok = P.Tok;
  // '@' ::opt nested-name-specifier_opt name template-args_opt, then one
  // call or, after a type, one braced-init-list (the decorator object).
  // A '::' after the name continues it; written with white space before it
  // ('@ns::d ::T f();') the declaration was meant to begin there.
  unsigned N = Tok.is(tok::coloncolon) ? 1 : 0;
  while (P.GetLookAheadToken(N).is(tok::identifier) &&
         P.GetLookAheadToken(N + 1).is(tok::coloncolon)) {
    if (P.GetLookAheadToken(N + 1).hasLeadingSpace()) {
      P.Diag(P.GetLookAheadToken(N + 1),
             diag::err_ti_decorator_scope_continues);
      for (unsigned I = 0; I <= N; ++I)
        P.ConsumeAnyToken();
      Stop = true;
      return ExprError();
    }
    N += 2;
  }
  if (Tok.isOneOf(tok::identifier, tok::coloncolon))
    P.TryAnnotateTypeOrScopeToken();
  if (!Tok.isOneOf(tok::identifier, tok::annot_cxxscope, tok::annot_template_id,
                   tok::annot_typename)) {
    P.Diag(Tok, diag::err_ti_decorator_expected_name);
    skipBadDecorator(P, Tok);
    Stop = true;
    return ExprError();
  }
  // A type is followed by its construction, which the primary expression
  // parses: '@T{...}', '@ns::T(1)'.
  bool IsType = Tok.is(tok::annot_typename) &&
                P.NextToken().isOneOf(tok::l_paren, tok::l_brace);
  ExprResult E = P.ParseCastExpression(CastParseKind::PrimaryExprOnly);
  if (!IsType && !E.isInvalid() && Tok.is(tok::l_paren)) {
    BalancedDelimiterTracker T(P, tok::l_paren);
    T.consumeOpen();
    SmallVector<Expr *, 4> Args;
    bool Bad = Tok.isNot(tok::r_paren) && P.ParseExpressionList(Args);
    if (T.consumeClose() || Bad) {
      E = ExprError();
    } else {
      E = P.Actions.ActOnCallExpr(P.getCurScope(), E.get(), T.getOpenLocation(),
                                  Args, T.getCloseLocation());
    }
  }
  return E;
}

bool TokenInjectionParser::parseDecorator(SmallVectorImpl<Expr *> &Out,
                                          bool OnParameter) {
  Token &Tok = P.Tok;
  SourceLocation AtLoc = P.ConsumeToken(); // '@'
  // A macro of the name after '@' is looked for first; its call is
  // expanded in front of the declaration and adds no decorator itself. In a
  // class template it runs for each specialization: not now.
  if (OnParameter && decoratorMacroAhead()) {
    if (!canRewriteParameter(AtLoc, /*ByMacro=*/true)) {
      skipDecoratorMacro();
      return true;
    }
    CurParameter->Macro = true;
    if (CurParameter->Mode == ParameterRewrite::PerSpecialization) {
      skipDecoratorMacro();
      return true;
    }
  }
  if (spliceDecoratorMacro())
    return true;
  SourceLocation Start = Tok.getLocation();
  // The decorator is called in a constant evaluation (SemaDecorator::call):
  // it may name an immediate function.
  EnterExpressionEvaluationContext ConstantEvaluated(
      P.Actions, Sema::ExpressionEvaluationContext::ConstantEvaluated);
  ExprResult E;
  if (Tok.is(tok::l_paren)) {
    // '@(' expression ')'
    BalancedDelimiterTracker T(P, tok::l_paren);
    T.consumeOpen();
    E = P.ParseExpression();
    if (T.consumeClose())
      E = ExprError();
  } else {
    bool Stop = false;
    E = parseNamedDecorator(Stop);
    if (Stop)
      return false;
  }
  if (E.isInvalid()) {
    skipBadDecorator(P, Tok);
    return false;
  }
  // The kind of a decorator is that of its parameter; a name of
  // both kinds is an error.
  if (P.Actions.TokenInjection().decorators().hasBothKinds(E.get())) {
    P.Diag(Start, diag::err_ti_decorator_both_kinds)
        << E.get()->getSourceRange();
    skipBadDecorator(P, Tok);
    return false;
  }
  if (!canFollowDecorator(P, Tok, P.NextToken())) {
    P.Diag(Start, diag::err_ti_decorator_grammar)
        << SourceRange(Start, Tok.getLocation());
    P.Diag(Start, diag::note_ti_decorator_grammar);
    skipBadDecorator(P, Tok);
    return false;
  }
  if (OnParameter &&
      P.Actions.TokenInjection().decorators().takesTokens(E.get()) &&
      !canRewriteParameter(AtLoc, /*ByMacro=*/false))
    return true;
  Out.push_back(E.get());
  return true;
}

//===----------------------------------------------------------------------===//
// Decorated parameters
//===----------------------------------------------------------------------===//

void TokenInjectionParser::parseParameterDecorators(
    ParameterDecorators &Out, Declarator *Function,
    ParameterRewrites &Rewrites) {
  if (P.Tok.isNot(tok::at))
    return;
  SourceLocation AtLoc = P.Tok.getLocation();
  if (Out.AtLoc.isInvalid())
    Out.AtLoc = AtLoc;
  if (!Function) {
    while (P.Tok.is(tok::at))
      if (!parseDecorator(Out.Callables, /*OnParameter=*/true))
        break;
    P.Diag(AtLoc, diag::err_ti_decorator_function_type_parameter);
    P.Diag(AtLoc, diag::note_ti_decorator_function_type_parameter);
    Out.Callables.clear();
    return;
  }
  ParameterSite Site{*Function, Rewrites, parameterRewriteMode(*Function)};
  llvm::SaveAndRestore SiteRAII(CurParameter, &Site);
  SmallVector<Token, 16> Written;
  if (keepsWrittenParameters(*Function) ||
      Function->getContext() == DeclaratorContext::Block)
    readWrittenParameter(Written);
  while (P.Tok.is(tok::at))
    if (!parseDecorator(Out.Callables, /*OnParameter=*/true))
      break;
  // With a macro in a class template, the parameter-declaration as written
  // is read for each specialization, its decorators with it.
  if (Site.Macro && Site.Mode == ParameterRewrite::PerSpecialization) {
    Out.Callables.clear();
    Out.Tokens = TokenSequence::create(P.Actions.Context, Written);
    appendWrittenParameter(Rewrites, Written);
    return;
  }
  // Those that take tokens run now, in the order written; the others run
  // on the parameter once the function is declared.
  SemaDecorator &SD = P.Actions.TokenInjection().decorators();
  SmallVector<Expr *, 2> Work;
  llvm::erase_if(Out.Callables, [&](Expr *E) {
    if (!SD.takesTokens(E))
      return false;
    Work.push_back(E);
    return true;
  });
  if (Work.empty() && !Site.Macro)
    return;
  appendWrittenParameter(Rewrites, Written);
  if (Work.empty())
    return;
  if (Site.Mode == ParameterRewrite::Now)
    rewriteParameter(Work, Out);
  else
    keepParameterTokens(Work, Out);
}

bool TokenInjectionParser::declaresTemplate(const Declarator &Function) {
  if (Function.getContext() == DeclaratorContext::LambdaExpr)
    return !P.Actions.getCurLambda()->TemplateParams.empty();
  return !P.Actions.InventedParameterInfos.back().TemplateParams.empty();
}

TokenInjectionParser::ParameterRewrite
TokenInjectionParser::parameterRewriteMode(const Declarator &Function) {
  if (declaresTemplate(Function))
    return ParameterRewrite::OfTemplate;
  // Template code read with the arguments known (a kept body, a
  // specialization's parameters) is rewritten as it is read.
  if ((P.TemplateParameterDepth != 0 ||
       P.Actions.CurContext->isDependentContext()) &&
      !P.Actions.TokenInjection().isParsingTemplateCode())
    return ParameterRewrite::PerSpecialization;
  return ParameterRewrite::Now;
}

bool TokenInjectionParser::canRewriteParameter(SourceLocation At,
                                               bool ByMacro) {
  // A parameter of a function type: the decorators are an error there, and
  // a macro is not expanded.
  if (!CurParameter)
    return !ByMacro;
  switch (CurParameter->Mode) {
  case ParameterRewrite::Now:
    if (CurParameter->Rewrites.At.isInvalid()) {
      CurParameter->Rewrites.At = At;
      CurParameter->Rewrites.ByMacro = ByMacro;
    }
    return true;
  case ParameterRewrite::PerSpecialization:
    // A member function of a class template, declared in the class or
    // defined outside it: rewritten for each specialization of the class, as
    // it is declared there. A block-scope function declaration in template
    // code: for each instantiation of the code around it.
    if (keepsWrittenParameters(CurParameter->Function) &&
        (isa<CXXRecordDecl>(P.Actions.CurContext) ||
         CurParameter->Function.getCXXScopeSpec().isNotEmpty()))
      return true;
    if (CurParameter->Function.getContext() == DeclaratorContext::Block)
      return true;
    P.Diag(At, diag::err_ti_decorator_on_parameter) << ByMacro;
    return false;
  case ParameterRewrite::OfTemplate:
    diagnoseParameterRewriteOfTemplate(CurParameter->Function, At, ByMacro);
    return false;
  }
  llvm_unreachable("unknown parameter rewrite");
}

void TokenInjectionParser::diagnoseParameterRewriteOfTemplate(
    Declarator &Function, SourceLocation At, bool ByMacro) {
  bool Lambda = Function.getContext() == DeclaratorContext::LambdaExpr;
  DeclarationName Name;
  if (!Lambda)
    Name = P.Actions.GetNameForDeclarator(Function).getName();
  P.Diag(At, diag::err_ti_parameter_rewrite_of_template)
      << ByMacro << Lambda << Name;
  P.Diag(At, diag::note_ti_parameter_rewrite_of_template);
}

void TokenInjectionParser::checkParameterRewrites(
    Declarator &Function, const ParameterRewrites &Rewrites) {
  if (Rewrites.At.isValid() && declaresTemplate(Function))
    diagnoseParameterRewriteOfTemplate(Function, Rewrites.At,
                                       Rewrites.ByMacro);
  if (!Rewrites.Written.empty())
    P.Actions.TokenInjection().decorators().noteWrittenParameters(
        Function, TokenSequence::create(P.Actions.Context, Rewrites.Written));
}

void TokenInjectionParser::skipRewrittenDefaultArgument(
    ParameterRewrites &Rewrites) {
  if (Rewrites.RewrittenUntil.isInvalid())
    return;
  if (P.Tok.is(tok::equal)) {
    CachedTokens Skipped;
    P.ConsumeToken();
    P.ConsumeAndStoreInitializer(Skipped, CachedInitKind::DefaultArgument);
  }
  if (P.Tok.getLocation() == Rewrites.RewrittenUntil)
    Rewrites.RewrittenUntil = SourceLocation();
}

void TokenInjectionParser::appendWrittenParameter(ParameterRewrites &Rewrites,
                                                  ArrayRef<Token> Written) {
  if (Written.empty())
    return;
  if (!Rewrites.Written.empty()) {
    Token &Comma = Rewrites.Written.emplace_back();
    Comma.startToken();
    Comma.setKind(tok::comma);
    Comma.setLocation(Written.front().getLocation());
  }
  Rewrites.Written.append(Written.begin(), Written.end());
}

bool TokenInjectionParser::keepsWrittenParameters(const Declarator &Function) {
  if (Function.getDeclSpec().isFriendSpecified())
    return false;
  return Function.getContext() == DeclaratorContext::Member ||
         (Function.getContext() == DeclaratorContext::File &&
          Function.getCXXScopeSpec().isNotEmpty());
}

void TokenInjectionParser::readWrittenParameter(SmallVectorImpl<Token> &Out) {
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  collectParameterTokens(Out);
  SmallVector<Token, 16> Again(Out.begin(), Out.end());
  Again.push_back(P.Tok);
  spliceTokens(Begin, Again);
}

void TokenInjectionParser::collectParameterTokens(SmallVectorImpl<Token> &Out) {
  CachedTokens Written;
  P.ConsumeAndStoreInitializer(Written, CachedInitKind::DefaultArgument);
  Out.append(Written.begin(), Written.end());
}

void TokenInjectionParser::rewriteParameter(SmallVectorImpl<Expr *> &Work,
                                            ParameterDecorators &Out) {
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  SourceLocation First = P.Tok.getLocation();
  SmallVector<Token, 16> Toks;
  collectParameterTokens(Toks);
  SourceRange WrittenRange(First, P.PrevTokLocation);
  bool Replaced = false, Discarded = false;
  P.Actions.TokenInjection().decorators().runOnParameterTokens(
      Work, Toks, P.Actions.CurContext, Replaced, Discarded, Out.Callables);
  if (CurParameter->Function.getContext() == DeclaratorContext::File &&
      keepsWrittenParameters(CurParameter->Function))
    CurParameter->Rewrites.RewrittenUntil = P.Tok.getLocation();
  if (Discarded) {
    Toks.clear();
    Out.Callables.clear();
    Out.Discarded = true;
  } else if (Replaced) {
    P.PP.relocateInjectedTokens(Toks, WrittenRange,
                                SrcMgr::ExpansionKind::Injection);
    prepareInjectedTokens(Toks);
  }
  Toks.push_back(P.Tok);
  spliceTokens(Begin, Toks);
}

void TokenInjectionParser::keepParameterTokens(ArrayRef<Expr *> Work,
                                               ParameterDecorators &Out) {
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  SmallVector<Token, 16> Toks;
  collectParameterTokens(Toks);
  Out.PerSpecialization.assign(Work.begin(), Work.end());
  Out.Tokens = TokenSequence::create(P.Actions.Context, Toks);
  Toks.push_back(P.Tok);
  spliceTokens(Begin, Toks);
}

void TokenInjectionParser::keepWrittenBody(FunctionDecl *FD,
                                           CachedTokens &Body) {
  if (Body.empty() ||
      llvm::none_of(FD->parameters(), [](const ParmVarDecl *Param) {
        return Param->hasAttr<TIParameterRewriteAttr>();
      }))
    return;
  // Without the end-of-file token that closes the cache.
  ArrayRef<Token> Toks(Body);
  while (!Toks.empty() && Toks.back().is(tok::eof))
    Toks = Toks.drop_back();
  if (Toks.empty())
    return;
  SourceLocation Loc = Toks.front().getLocation();
  FD->addAttr(TIWrittenBodyAttr::CreateImplicit(
      P.Actions.Context, TokenSequence::create(P.Actions.Context, Toks),
      SourceRange(Loc)));
  // The template's own body is empty: each specialization reads the written
  // one with its own parameters, which may have other names.
  SmallVector<Token, 3> Empty;
  for (tok::TokenKind K : {tok::l_brace, tok::r_brace}) {
    Token &T = Empty.emplace_back();
    T.startToken();
    T.setKind(K);
    T.setLocation(Loc);
    T.setLength(0);
  }
  Empty.append(Body.end() - (Body.size() - Toks.size()), Body.end());
  Body.assign(Empty.begin(), Empty.end());
}

void TokenInjectionParser::attachParameterDecorators(
    Decl *Param, const ParameterDecorators &D) {
  if (D.Tokens)
    Param->addAttr(TIParameterRewriteAttr::CreateImplicit(
        P.Actions.Context, const_cast<Expr **>(D.PerSpecialization.data()),
        D.PerSpecialization.size(), D.Tokens, SourceRange(D.AtLoc)));
  if (!D.Callables.empty())
    P.Actions.TokenInjection().decorators().attach(Param, D.Callables, D.AtLoc,
                                                   /*PerSpecialization=*/false,
                                                   /*AfterTemplateHead=*/false);
}

//===----------------------------------------------------------------------===//
// Decorated declarations
//===----------------------------------------------------------------------===//

void TokenInjectionParser::DecoratedDeclaration::takePendingReplacement(
    const ParsedAttributes &Attrs, const ParsedAttributes *Before) {
  // The first declaration of the tokens of a replacement begins where they
  // were put (parseReplacement); a declaration elsewhere means they began
  // with none. Attributes it begins with may have been parsed already
  // (they belong to the declaration).
  if (!TIP.PendingReplacement)
    return;
  Parser &P = TIP.P;
  SourceLocation At = TIP.PendingReplacementAt;
  if (P.Tok.getLocation() == At || Attrs.Range.getBegin() == At ||
      (Before && Before->Range.getBegin() == At))
    Replacing = std::move(TIP.PendingReplacement);
  else
    P.Actions.TokenInjection().decorators().checkReplacement(
        *std::exchange(TIP.PendingReplacement, nullptr), nullptr);
}

bool TokenInjectionParser::DecoratedDeclaration::parseDecoratorsAndAttributes(
    ParsedAttributes &Attrs, SourceLocation &AfterDecorators) {
  Parser &P = TIP.P;
  // Decorators and attribute-specifiers in any order; a macro after '@' may
  // bring either.
  bool Valid = true;
  for (;;) {
    // GNU and Microsoft attribute-specifiers before a decorator belong to
    // the decl-specifier-seq: their tokens are held while the decorators are
    // parsed and put back in front of the declaration.
    CachedTokens Held;
    for (;;) {
      while (P.Tok.is(tok::at))
        Valid &= TIP.parseDecorator(Decorators);
      AfterDecorators = P.Tok.getLocation();
      bool Parsed = P.MaybeParseCXX11Attributes(Attrs);
      if (TIP.attributesThenDecorator()) {
        while (P.Tok.isOneOf(tok::kw___attribute, tok::kw___declspec)) {
          Held.push_back(P.Tok);
          P.ConsumeToken();
          Held.push_back(P.Tok);
          P.ConsumeParen();
          P.ConsumeAndStoreUntil(tok::r_paren, Held, /*StopAtSemi=*/false,
                                 /*ConsumeFinalToken=*/true);
        }
        Parsed = true;
      }
      if (!Parsed || P.Tok.isNot(tok::at))
        break;
    }
    if (!Held.empty()) {
      AfterDecorators = Held.front().getLocation();
      Preprocessor::CurrentTokenMark Mark = P.PP.markCurrentToken(P.Tok);
      Held.push_back(P.Tok);
      TIP.spliceTokens(Mark, Held);
    }
    // Those that take the tokens run now; what they leave may
    // begin with decorators again.
    if (!Valid || !TIP.runTokenDecorators(*this))
      break;
  }
  return Valid;
}

void TokenInjectionParser::DecoratedDeclaration::placeLinkagePrefix(
    SourceLocation &AfterDecorators) {
  Parser &P = TIP.P;
  // `export` and `extern "C"` without braces stay where they were
  // written; the declaration begins after them. Those that take the tokens
  // took them aside (runTokenDecorators); they are put back.
  if (Prefix.empty()) {
    unsigned N = TIP.linkagePrefixLength();
    for (unsigned I = 0; I != N; ++I)
      Prefix.push_back(I ? P.GetLookAheadToken(I) : P.Tok);
    if (N)
      AfterDecorators = P.GetLookAheadToken(N).getLocation();
    return;
  }
  AfterDecorators = P.Tok.getLocation();
  Preprocessor::CurrentTokenMark Mark = P.PP.markCurrentToken(P.Tok);
  SmallVector<Token, 4> Back(Prefix.begin(), Prefix.end());
  Back.push_back(P.Tok);
  TIP.spliceTokens(Mark, Back);
}

TokenInjectionParser::DecoratedDeclaration::DecoratedDeclaration(
    TokenInjectionParser &TIP, DecoratorSite Site, ParsedAttributes &Attrs,
    const ParsedAttributes *Before)
    : TIP(TIP), Prev(TIP.PendingDecorated), Site(Site) {
  Parser &P = TIP.P;
  AtLoc = P.Tok.getLocation();
  takePendingReplacement(Attrs, Before);
  // Decorators after a template-head or in a templated entity run on each
  // specialization.
  PerSpecialization = Site == DecoratorSite::AfterTemplateHead ||
                      P.Actions.CurContext->isDependentContext();
  SourceLocation AfterDecorators;
  // A declaration with a decorator that had errors is parsed as if it had
  // none.
  if (!parseDecoratorsAndAttributes(Attrs, AfterDecorators))
    Decorators.clear();
  placeLinkagePrefix(AfterDecorators);
  // The declaration as written begins here, attributes after the decorators
  // included (std::meta::declaration_tokens_of).
  if (const TokenRecorder *R = P.Actions.TokenInjection().getTokenRecorder())
    FirstToken = R->find(AfterDecorators);
  if (MemberDeclarationScope *M = TIP.InnermostMemberDeclaration;
      M && Site != DecoratorSite::Enumerator)
    M->decoratorsEnd(AtLoc, AfterDecorators);
  // Attributes may follow the decorators too.
  P.MaybeParseCXX11Attributes(Attrs);
  Context = P.Actions.CurContext;
  ErrorsBefore = P.Diags.getNumErrors();
  LastBefore = Context->getLastDeclNoLoad();
  UsingDirectivesBefore = llvm::size(P.getCurScope()->using_directives());
  TIP.PendingDecorated = this;
  P.Actions.TokenInjection().decorators().hold();
}

static SmallVector<Decl *, 4> declarationsAfter(DeclContext *DC, Decl *After);

namespace {
/// The tokens of an array, from \p I.
struct ArrayCursor {
  ArrayRef<Token> Toks;
  size_t I;
  size_t Begin;
  Token Eof;
  ArrayCursor(ArrayRef<Token> Toks, size_t I) : Toks(Toks), I(I), Begin(I) {
    Eof.startToken();
    Eof.setKind(tok::eof);
  }
  const Token &tok() const { return I < Toks.size() ? Toks[I] : Eof; }
  const Token &next() const { return I + 1 < Toks.size() ? Toks[I + 1] : Eof; }
  void take() { ++I; }
  const Token *taken(unsigned N) const {
    return I - Begin > N ? &Toks[I - 1 - N] : nullptr;
  }
};
} // namespace

/// Takes the bracketed group that begins at the current token of \p C.
template <class Cursor> static void takeGroup(Cursor &C) {
  unsigned Depth = 0;
  do {
    if (C.tok().is(tok::eof))
      return;
    if (C.tok().isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
      ++Depth;
    else if (C.tok().isOneOf(tok::r_paren, tok::r_square, tok::r_brace))
      --Depth;
    C.take();
  } while (Depth);
}

/// Takes the template-heads at the current token of \p C ('class' in them is
/// not a class-key); false if the tokens end inside one.
template <class Cursor> static bool takeTemplateHeads(Cursor &C) {
  while (C.tok().is(tok::kw_template) && C.next().is(tok::less)) {
    C.take();
    unsigned Angle = 0;
    do {
      if (C.tok().is(tok::eof))
        return false;
      if (C.tok().isOneOf(tok::l_paren, tok::l_square, tok::l_brace)) {
        takeGroup(C);
        continue;
      }
      if (C.tok().is(tok::less))
        ++Angle;
      else if (C.tok().is(tok::greater))
        --Angle;
      else if (C.tok().is(tok::greatergreater))
        Angle = Angle >= 2 ? Angle - 2 : 0;
      C.take();
    } while (Angle);
  }
  return true;
}

namespace {
/// What scanDeclaration has seen of a declaration so far.
struct DeclarationShape {
  bool ClassLike = false, Namespace = false, SawEqual = false,
       BaseClause = false;
  /// A parenthesized group of a declarator (not of an attribute, alignas,
  /// decltype or a base clause), so a '{' after it is a function body, also
  /// with a class-key before it (`struct S *f() { }`).
  bool SawParen = false;
  /// The ctor-initializer of a constructor, where a '{' after a name is the
  /// braced initializer of a member or base, not the body.
  bool MemInit = false;
};
} // namespace

/// Takes the 'requires' at the current token of \p C; when a
/// requires-expression starts there (after the 'requires' of a
/// requires-clause, an operator or a '('), its parameters and its body too:
/// they are not the function's.
template <class Cursor> static void takeRequires(Cursor &C) {
  const Token *Last = C.taken(0);
  C.take();
  if (!Last ||
      !Last->isOneOf(tok::kw_requires, tok::ampamp, tok::pipepipe, tok::exclaim,
                     tok::l_paren, tok::equal, tok::comma))
    return;
  if (C.tok().is(tok::l_paren))
    takeGroup(C);
  if (C.tok().is(tok::l_brace))
    takeGroup(C);
}

/// Takes the braces at the current token of \p C; true if they end the
/// declaration: the body of a namespace, a linkage specification or a
/// function (with the handlers of a function-try-block).
template <class Cursor>
static bool takeBraces(Cursor &C, const DeclarationShape &Shape) {
  const Token *Last = C.taken(0), *BeforeLast = C.taken(1);
  bool Linkage = Last && BeforeLast && BeforeLast->is(tok::kw_extern) &&
                 tok::isStringLiteral(Last->getKind());
  bool Initializer =
      Shape.MemInit && Last &&
      Last->isOneOf(tok::identifier, tok::greater, tok::greatergreater);
  takeGroup(C);
  if (Initializer)
    return false;
  if (Shape.Namespace || Linkage)
    return true;
  if (!Shape.SawParen || Shape.SawEqual)
    return false;
  while (C.tok().is(tok::kw_catch)) {
    C.take();
    if (C.tok().is(tok::l_paren))
      takeGroup(C);
    if (C.tok().is(tok::l_brace))
      takeGroup(C);
  }
  return true;
}

/// Takes the tokens of one declaration from \p C: up to its ';' or to the '}'
/// that ends a function body, a namespace or a linkage specification, found
/// by pairing brackets; template-heads first. \p InStatement: of a statement
/// place, up to the ';', ')' or ':' that ends it there, which is not taken.
template <class Cursor>
static void scanDeclaration(Cursor &C, bool InStatement = false) {
  if (!takeTemplateHeads(C))
    return;
  DeclarationShape Shape;
  for (;;) {
    switch (C.tok().getKind()) {
    case tok::eof:
    case tok::r_paren:
    case tok::r_square:
    case tok::r_brace:
      // The end of what encloses the declaration.
      return;
    case tok::semi:
      if (!InStatement)
        C.take();
      return;
    case tok::kw_class:
    case tok::kw_struct:
    case tok::kw_union:
    case tok::kw_enum:
      Shape.ClassLike = true;
      C.take();
      break;
    case tok::kw_namespace:
      Shape.Namespace = true;
      C.take();
      break;
    case tok::equal:
      Shape.SawEqual = true;
      C.take();
      break;
    case tok::l_paren: {
      const Token *Last = C.taken(0);
      if (!Shape.BaseClause &&
          !(Last && Last->isOneOf(tok::kw_alignas, tok::kw_decltype,
                                  tok::kw___attribute, tok::kw___declspec,
                                  tok::kw_noexcept, tok::kw_explicit,
                                  tok::kw_requires)))
        Shape.SawParen = true;
      takeGroup(C);
      break;
    }
    case tok::colon:
      // The range of a range-for.
      if (InStatement && !Shape.ClassLike)
        return;
      // The base clause of a class, or the underlying type of an enum; after
      // the parameters of a function, its ctor-initializer.
      Shape.BaseClause |= Shape.ClassLike && !Shape.SawParen;
      Shape.MemInit |= Shape.SawParen && !Shape.SawEqual && !Shape.BaseClause;
      C.take();
      break;
    case tok::l_square:
      takeGroup(C);
      break;
    case tok::kw_requires:
      takeRequires(C);
      break;
    case tok::l_brace:
      if (takeBraces(C, Shape))
        return;
      break;
    default:
      C.take();
      break;
    }
  }
}

void TokenInjectionParser::collectDeclarationTokens(SmallVectorImpl<Token> &Out,
                                                    bool InStatement) {
  /// The parser's tokens, taken into \p Out as they are consumed.
  struct ParserCursor {
    Parser &P;
    SmallVectorImpl<Token> &Out;
    const Token &tok() const { return P.Tok; }
    const Token &next() const { return P.NextToken(); }
    void take() {
      Out.push_back(P.Tok);
      P.ConsumeAnyToken();
    }
    /// The \p N-th token taken, from the last (0: the last); null if there is
    /// none.
    const Token *taken(unsigned N) const {
      return N < Out.size() ? &Out[Out.size() - 1 - N] : nullptr;
    }
  };
  ParserCursor C{P, Out};
  scanDeclaration(C, InStatement);
}

unsigned TokenInjectionParser::linkagePrefixLength() {
  unsigned N = 0;
  auto At = [&](unsigned I) -> const Token & {
    return I ? P.GetLookAheadToken(I) : P.Tok;
  };
  for (;;) {
    if (At(N).is(tok::kw_export) && At(N + 1).isNot(tok::l_brace))
      N += 1;
    else if (At(N).is(tok::kw_extern) &&
             tok::isStringLiteral(At(N + 1).getKind()) &&
             At(N + 2).isNot(tok::l_brace))
      N += 2;
    else
      return N;
  }
}

/// The end of the first declaration of the tokens of a replacement \p Toks,
/// after the access-specifiers before it; \p Begin
/// receives where the declaration begins.
static size_t firstDeclarationEnd(ArrayRef<Token> Toks, size_t &Begin,
                                  bool InStatement = false) {
  Begin = 0;
  while (Begin + 1 < Toks.size() &&
         Toks[Begin].isOneOf(tok::kw_public, tok::kw_protected,
                             tok::kw_private) &&
         Toks[Begin + 1].is(tok::colon))
    Begin += 2;
  ArrayCursor C(Toks, Begin);
  scanDeclaration(C, InStatement);
  return C.I;
}

void TokenInjectionParser::applyTokenOperations(
    DecoratedDeclaration &D, ArrayRef<SemaDecorator::Operation> Ops,
    TokenDecoratorQueue &Q, unsigned I, SmallVectorImpl<Token> &Toks,
    bool &Replaced, bool &Discarded) {
  SemaDecorator &SD = P.Actions.TokenInjection().decorators();
  SmallVector<Expr *, 2> Next;
  for (const SemaDecorator::Operation &Op : Ops) {
    switch (Op.Kind) {
    case SemaDecorator::KeepKind:
      break;
    case SemaDecorator::ReplaceKind:
      Toks.assign(Op.Tokens->tokens().begin(), Op.Tokens->tokens().end());
      Replaced = true;
      break;
    case SemaDecorator::DiscardKind:
      Discarded = true;
      break;
    case SemaDecorator::ThenKind:
      // At once on the tokens, or on the parsed entity.
      if (Expr *E =
              SD.nameMetafunctionIn(P.Actions.CurContext, Op.Metafn, Op.Site)) {
        if (SD.takesTokens(Op.Metafn)) {
          Next.push_back(E);
        } else {
          unsigned J =
              llvm::upper_bound(Q.InfoAt, Q.WorkAt[I]) - Q.InfoAt.begin();
          D.Decorators.insert(D.Decorators.begin() + J, E);
          Q.InfoAt.insert(Q.InfoAt.begin() + J, Q.WorkAt[I]);
        }
      }
      break;
    default:
      D.PreOps.push_back(Op);
      break;
    }
  }
  Q.Work.insert(Q.Work.begin() + I + 1, Next.begin(), Next.end());
  Q.WorkAt.insert(Q.WorkAt.begin() + I + 1, Next.size(), Q.WorkAt[I]);
}

/// The tokens of a declaration a decorator discarded: an empty declaration
/// at \p Loc.
static Token emptyDeclarationToken(SourceLocation Loc) {
  Token Semi;
  Semi.startToken();
  Semi.setKind(tok::semi);
  Semi.setLocation(Loc);
  Semi.setLength(0);
  return Semi;
}

bool TokenInjectionParser::runTokenDecorators(DecoratedDeclaration &D) {
  SemaDecorator &SD = P.Actions.TokenInjection().decorators();
  // The queue: those that take tokens first; each keeps its
  // place among the decorators as written, and one brought in by then()
  // takes the place right after the one that brought it in.
  TokenDecoratorQueue Q;
  SmallVector<Expr *, 2> Info;
  for (unsigned I = 0; I != D.Decorators.size(); ++I) {
    bool Tokens = SD.takesTokens(D.Decorators[I]);
    (Tokens ? Q.Work : Info).push_back(D.Decorators[I]);
    (Tokens ? Q.WorkAt : Q.InfoAt).push_back(I);
  }
  if (Q.Work.empty())
    return false;
  D.Decorators = std::move(Info);
  // Not part of the declaration: aside until the decorators
  // have been parsed (DecoratedDeclaration).
  for (unsigned I = 0, N = linkagePrefixLength(); I != N; ++I) {
    D.Prefix.push_back(P.Tok);
    P.ConsumeAnyToken();
  }
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  SourceLocation First = P.Tok.getLocation();
  SmallVector<Token, 32> Toks;
  collectDeclarationTokens(Toks, D.Site == DecoratorSite::Statement);
  SourceRange Written(First, P.PrevTokLocation);
  bool Replaced = false, Discarded = false;
  for (unsigned I = 0; I != Q.Work.size() && !Discarded; ++I) {
    SmallVector<SemaDecorator::Operation, 4> Ops;
    if (!SD.callOnTokens(Q.Work[I], Toks, Q.Work[I]->getBeginLoc(), Ops))
      break;
    applyTokenOperations(D, Ops, Q, I, Toks, Replaced, Discarded);
  }
  if (Discarded) {
    // Nothing is parsed, and nothing runs on it.
    Toks.assign(1, emptyDeclarationToken(First));
    D.Decorators.clear();
    D.PreOps.clear();
  } else if (Replaced) {
    P.PP.relocateInjectedTokens(Toks, Written,
                                SrcMgr::ExpansionKind::Injection);
    prepareInjectedTokens(Toks);
  }
  Toks.push_back(P.Tok);
  spliceTokens(Begin, Toks);
  return true;
}

TokenInjectionParser::DecoratedDeclaration::~DecoratedDeclaration() {
  Parser &P = TIP.P;
  TIP.PendingDecorated = Prev;
  SemaDecorator &SD = P.Actions.TokenInjection().decorators();
  if (!Taken) {
    if (Decl *Entity = TIP.findDecoratedEntity(*this))
      TIP.takeAndRunDecorators(*this, Entity);
    else if (Replacing)
      SD.checkReplacement(*Replacing, nullptr);
  }
  // A class or enumeration defined in a decorated declaration
  // that also declares a variable: it is not clear what is decorated.
  // Whichever of them took the decorators.
  if (Taken && !Decorators.empty() && !DiagnosedSecondDeclarator) {
    // Written here, not made by a define_outside.
    auto Written = [](Decl *N) {
      return !N->isImplicit() && N->getLocation().isFileID();
    };
    SmallVector<Decl *, 4> After = declarationsAfter(Context, LastBefore);
    bool Defines =
        isa<TagDecl>(Taken) || llvm::any_of(After, [&](Decl *N) {
          auto *TD = dyn_cast<TagDecl>(N);
          return TD && Written(N) && TD->isThisDeclarationADefinition();
        });
    if (Defines && llvm::any_of(After, [&](Decl *N) {
          return isa<VarDecl, FieldDecl, TypedefNameDecl>(N) && Written(N);
        })) {
      P.Diag(AtLoc, diag::err_ti_decorated_multiple_declarators);
      DiagnosedSecondDeclarator = true;
    }
  }
  bool Replaced = Taken && SD.isReplaced(Taken);
  if (Taken && !Replaced)
    TIP.applyGivenCode(Taken);
  // From now on declaration_tokens_of gives the whole declaration.
  if (Taken && !Decorators.empty() && !Replaced)
    TIP.recordDeclarationTokens(*this, Taken);
  SD.release();
  // The tokens of a replacement are parsed in place of the declaration.
  if (Replaced)
    TIP.parseReplacement(SD.takeReplacement(Taken), Prefix, Suffix,
                         Site == DecoratorSite::Statement);
  // What waits for the end of the declaration waits for the outermost class
  // if the declaration is a member; one in a block (of a member function)
  // runs now, in the block.
  if (P.ClassStack.empty())
    SD.flushFinal();
  else if (Taken && Taken->getLexicalDeclContext()->isFunctionOrMethod())
    SD.flushLocalFinals();
}

/// The declarations of \p DC after \p After (all of them if it is null).
static SmallVector<Decl *, 4> declarationsAfter(DeclContext *DC, Decl *After) {
  SmallVector<Decl *, 4> Result;
  for (Decl *D = After ? After->getNextDeclInContext()
                       : *DC->noload_decls_begin();
       D; D = D->getNextDeclInContext())
    Result.push_back(D);
  return Result;
}

namespace {
/// The entities a decorated declaration added to its scope, the first of
/// each kind; or why it declared none.
struct EntityCandidates {
  Decl *Template = nullptr, *Class = nullptr, *Enum = nullptr, *Fn = nullptr,
       *Alias = nullptr, *Var = nullptr, *Namespace = nullptr;
  /// The kind of declaration that declares no entity, for
  /// err_ti_decorator_no_entity; -1 for none.
  int NoEntity = -1;

  static void keepFirst(Decl *&Slot, Decl *N) {
    if (!Slot)
      Slot = N;
  }

  void add(Decl *N);
  void addFriend(FriendDecl *FrD);
  /// A template (a concept too), a class, an enumeration, a function, an
  /// alias, a variable or a namespace, in this order of preference.
  Decl *preferred() const {
    for (Decl *Found : {Template, Class, Enum, Fn, Alias, Var, Namespace})
      if (Found)
        return Found;
    return nullptr;
  }
};
} // namespace

void EntityCandidates::add(Decl *N) {
  if (N->isImplicit())
    return;
  // A deduction guide is not in the list.
  if (isa<CXXDeductionGuideDecl>(N) ||
      (isa<FunctionTemplateDecl>(N) &&
       isa<CXXDeductionGuideDecl>(
           cast<FunctionTemplateDecl>(N)->getTemplatedDecl()))) {
    NoEntity = 6;
  } else if (isa<TemplateDecl>(N)) {
    keepFirst(Template, N);
  } else if (isa<EnumDecl>(N)) {
    keepFirst(Enum, N);
  } else if (auto *RD = dyn_cast<RecordDecl>(N)) {
    if (auto *CRD = dyn_cast<CXXRecordDecl>(RD);
        CRD && CRD->isInjectedClassName())
      return;
    if (auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(RD))
      if (Spec->getSpecializationKind() ==
              TSK_ExplicitInstantiationDeclaration ||
          Spec->getSpecializationKind() ==
              TSK_ExplicitInstantiationDefinition) {
        NoEntity = 3;
        return;
      }
    keepFirst(Class, RD);
  } else if (isa<FunctionDecl>(N)) {
    keepFirst(Fn, N);
  } else if (isa<TypedefNameDecl>(N)) {
    keepFirst(Alias, N);
  } else if (isa<VarDecl, FieldDecl, EnumConstantDecl>(N)) {
    keepFirst(Var, N);
  } else if (isa<NamespaceDecl, NamespaceAliasDecl>(N)) {
    keepFirst(Namespace, N);
  } else if (isa<UsingDecl, UsingPackDecl>(N)) {
    NoEntity = 0;
  } else if (isa<UsingDirectiveDecl>(N)) {
    NoEntity = 1;
  } else if (isa<UsingEnumDecl>(N)) {
    NoEntity = 2;
  } else if (isa<StaticAssertDecl>(N)) {
    NoEntity = 4;
  } else if (auto *FrD = dyn_cast<FriendDecl>(N)) {
    addFriend(FrD);
  }
}

void EntityCandidates::addFriend(FriendDecl *FrD) {
  // The entity the friend declaration declares, the namespace-scope function
  // or the class; `friend X;` declares nothing.
  if (NamedDecl *F = FrD->getFriendDecl()) {
    if (isa<TemplateDecl>(F))
      keepFirst(Template, F);
    else if (isa<FunctionDecl>(F))
      keepFirst(Fn, F);
    return;
  }
  TypeSourceInfo *TSI = FrD->getFriendType();
  if (!TSI)
    return;
  const auto *TT = TSI->getType()->getAs<TagType>();
  if (TT && TT->getKeyword() != ElaboratedTypeKeyword::None)
    keepFirst(Class, TSI->getType()->getAsTagDecl());
  else
    NoEntity = 5;
}

/// Appends to \p New what the linkage specifications and export
/// declarations among them contain: they stand for it. With \p Check, a
/// braced block of several declarations is an error at \p AtLoc (one
/// declaration, one declarator); false then.
static bool expandLinkageBlocks(Parser &P, SmallVectorImpl<Decl *> &New,
                                bool Check, SourceLocation AtLoc) {
  for (unsigned I = 0; I != New.size(); ++I) {
    if (!isa<LinkageSpecDecl, ExportDecl>(New[I]))
      continue;
    SmallVector<Decl *, 4> Inner =
        declarationsAfter(cast<DeclContext>(New[I]), nullptr);
    if (Check && llvm::count_if(Inner, [](Decl *N) {
                   return !N->isImplicit() && N->getLocation().isFileID();
                 }) > 1) {
      P.Diag(AtLoc, diag::err_ti_decorated_multiple_declarators);
      return false;
    }
    New.append(Inner.begin(), Inner.end());
  }
  return true;
}

Decl *
TokenInjectionParser::findDecoratedEntity(const DecoratedDeclaration &D) const {
  // What the declaration added to its scope (a namespace: its definition has
  // been parsed).
  bool HasWork = !D.Decorators.empty() || !D.PreOps.empty();
  SmallVector<Decl *, 4> New = declarationsAfter(D.Context, D.LastBefore);
  if (!expandLinkageBlocks(P, New, HasWork && !D.DiagnosedSecondDeclarator,
                           D.AtLoc))
    return nullptr;
  EntityCandidates Found;
  for (Decl *N : New)
    Found.add(N);
  // A using-directive at block scope is only in the scope.
  if (llvm::size(P.getCurScope()->using_directives()) !=
      D.UsingDirectivesBefore)
    Found.NoEntity = 1;
  if (Decl *Entity = Found.preferred())
    return Entity;
  if (!HasWork)
    return nullptr;
  if (Found.NoEntity >= 0)
    P.Diag(D.AtLoc, diag::err_ti_decorator_no_entity) << Found.NoEntity;
  else if (P.Diags.getNumErrors() == D.ErrorsBefore)
    P.Diag(D.AtLoc, diag::err_ti_decorator_no_declaration);
  return nullptr;
}

/// A friend declaration of a class template that names a class
/// or function not depending on the template's parameters declares one
/// entity.
static bool isOneFriend(const DeclContext *DC, const Decl *Entity) {
  const auto *Cls = dyn_cast<CXXRecordDecl>(DC);
  if (!Cls)
    return false;
  // A friend function (its friend declaration is made after it).
  if (const auto *FD = dyn_cast<FunctionDecl>(Entity))
    return FD->getFriendObjectKind() != Decl::FOK_None &&
           FD->getLexicalDeclContext() == Cls &&
           !FD->getType()->isDependentType() &&
           !(FD->getQualifier() && FD->getQualifier().isDependent());
  for (const Decl *M : Cls->decls()) {
    const auto *FrD = dyn_cast<FriendDecl>(M);
    if (!FrD)
      continue;
    if (const TypeSourceInfo *TSI = FrD->getFriendType())
      if (TSI->getType()->getAsTagDecl() == Entity)
        return !TSI->getType()->isDependentType();
  }
  return false;
}

/// The declaration of the friend function \p FD of a class template (its
/// pattern, an entity of its own in Clang) in its namespace, if one comes
/// before it: the entity it names.
static FunctionDecl *declarationBefore(ASTContext &C, FunctionDecl *FD) {
  DeclContext *DC = FD->getDeclContext()->getRedeclContext();
  for (NamedDecl *ND : DC->lookup(FD->getDeclName()))
    if (auto *Prev = dyn_cast<FunctionDecl>(ND);
        Prev && Prev != FD && !Prev->getDescribedFunctionTemplate() &&
        !Prev->getLexicalDeclContext()->isDependentContext() &&
        C.hasSameType(Prev->getType(), FD->getType()))
      return Prev;
  return nullptr;
}

bool TokenInjectionParser::runsPerSpecialization(const DecoratedDeclaration &D,
                                                 Decl *&Entity,
                                                 FunctionDecl *&OnceFriend,
                                                 Decl *&DeclaredBefore) {
  // A concept has no specializations: decorators after its template-head
  // run once, on the concept.
  if (isa<ConceptDecl>(Entity) && !D.Context->isDependentContext())
    return false;
  // A partial specialization: its decorators run once, at its declaration.
  if (!D.PerSpecialization || isa<VarTemplatePartialSpecializationDecl>(Entity))
    return false;
  // One entity, not one per specialization: its decorators run once, here,
  // unless they depend on the template's parameters themselves.
  if (D.Site == DecoratorSite::AfterTemplateHead ||
      !isOneFriend(D.Context, Entity) ||
      llvm::any_of(D.Decorators,
                   [](Expr *E) { return E->isInstantiationDependent(); }))
    return true;
  // A function declared before: the decorators act on that declaration.
  // Otherwise on this one; what they annotate it with goes to the function
  // once, with the first specialization that declares it
  // (SemaDecorator::takeFriendAnnotation).
  if (auto *FD = dyn_cast<FunctionDecl>(Entity)) {
    if (FunctionDecl *Prev = declarationBefore(P.Actions.Context, FD))
      Entity = DeclaredBefore = Prev;
    else
      OnceFriend = FD;
  }
  return false;
}

bool TokenInjectionParser::substituteKnownDecorators(DecoratedDeclaration &D,
                                                     Decl *Owner) {
  // A decorated local declaration in a body read for a specialization runs
  // where it is read, with the arguments known, so what it declares or
  // replaces is what the code after it means. (The decorator is named as the
  // callee of a constant call: nameMetafunctionIn.)
  if (D.Site == DecoratorSite::AfterTemplateHead ||
      !Owner->getLexicalDeclContext()->isFunctionOrMethod())
    return false;
  SmallVector<Expr *, 2> KnownDecorators;
  {
    EnterExpressionEvaluationContext Eval(
        P.Actions, Sema::ExpressionEvaluationContext::ConstantEvaluated);
    if (!P.Actions.TokenInjection().substituteKnown(
            D.Decorators, KnownDecorators, /*Evaluated=*/true))
      return false;
  }
  D.Decorators.assign(KnownDecorators.begin(), KnownDecorators.end());
  return true;
}

void TokenInjectionParser::takeAndRunDecorators(DecoratedDeclaration &D,
                                                Decl *Entity,
                                                bool RecordTokens,
                                                bool InitializerPending) {
  D.Taken = Entity;
  // The default arguments that waited for the decorators, also when they
  // do not run.
  llvm::scope_exit DefaultArguments(
      [&] { parseDeferredDefaultArguments(D, Entity); });
  SemaDecorator &SD = P.Actions.TokenInjection().decorators();
  if (D.Replacing && !SD.checkReplacement(*D.Replacing, Entity))
    D.Replacing.reset();
  if (!D.hasWork() || Entity->isInvalidDecl())
    return;
  FunctionDecl *OnceFriend = nullptr;
  Decl *DeclaredBefore = nullptr;
  bool PerSpecialization =
      runsPerSpecialization(D, Entity, OnceFriend, DeclaredBefore);
  llvm::scope_exit OnceAnnotations([&] {
    if (OnceFriend)
      SD.noteFriendAnnotations(OnceFriend);
  });
  // The attribute goes on the declaration itself (the pattern of a
  // template); Sema runs the decorators on the entity it declares.
  Decl *Owner = Entity;
  if (auto *TD = dyn_cast<TemplateDecl>(Owner))
    if (Decl *Pattern = TD->getTemplatedDecl())
      Owner = Pattern;
  if (PerSpecialization && substituteKnownDecorators(D, Owner))
    PerSpecialization = false;
  if (!D.Decorators.empty() &&
      !SD.attach(Owner, D.Decorators, D.AtLoc, PerSpecialization,
                 PerSpecialization &&
                     D.Site == DecoratorSite::AfterTemplateHead))
    return;
  if (RecordTokens)
    recordDeclarationTokens(D, Owner);
  if (PerSpecialization) {
    // They run on each specialization, where it is instantiated
    // (SemaDecorator.h, "Per-specialization decorators").
    // Those that ran on the tokens ran once.
    if (!D.PreOps.empty()) {
      SemaDecorator::RunContext Ctx;
      SD.applyOperations(Owner, Ctx, D.PreOps);
    }
    return;
  }
  SemaDecorator::RunContext Ctx;
  Ctx.InitializerPending = InitializerPending;
  if (DeclaredBefore ||
      (isa<TagDecl>(Entity) &&
       P.PP.getSourceManager().isBeforeInTranslationUnit(
           Entity->getLocation(), D.AtLoc)))
    Ctx.DeclaredBefore = Entity;
  SD.run(Owner, Ctx, D.Replacing.get(), D.PreOps);
}

size_t TokenInjectionParser::replacementDeclarationEnd(ArrayRef<Token> Toks,
                                                      size_t &Begin,
                                                      bool InStatement) {
  return firstDeclarationEnd(Toks, Begin, InStatement);
}

void TokenInjectionParser::parseReplacement(
    std::unique_ptr<SemaDecorator::Replacement> R, ArrayRef<Token> Prefix,
    ArrayRef<Token> Suffix, bool InStatement) {
  if (!R)
    return;
  SemaDecorator &SD = P.Actions.TokenInjection().decorators();
  ArrayRef<Token> All = R->Tokens->tokens();
  // The first declaration takes the place of the replaced one, parsed like
  // tokens written there (the access-specifiers before it stay in effect); the
  // declarations after it land where define_outside would put them.
  size_t Begin;
  size_t End = firstDeclarationEnd(All, Begin, InStatement);
  if (End == Begin) {
    SD.checkReplacement(*R, nullptr);
    return;
  }
  // In a statement place they are one declaration of that place, with no
  // terminating ';': what follows it is a syntax error there.
  if (!InStatement && End < All.size()) {
    SemaDecorator::Operation Rest;
    Rest.Kind = SemaDecorator::DefineOutsideKind;
    Rest.Tokens = TokenSequence::create(P.Actions.Context, All.drop_front(End));
    Rest.Site = R->Site;
    R->Inherited.push_back(Rest);
  }
  // Inside the export or linkage specification it was written in.
  SmallVector<Token, 32> Toks(All.begin(),
                              InStatement ? All.end() : All.begin() + End);
  // An explicit specialization of a function template (g<int>) stays the
  // template's specialization, which the tokens redeclare: the
  // replaced declaration is no definition then. They redeclare it after
  // 'template <>', which std::meta::decl_of does not write, as for a class:
  // unless they begin with it.
  auto *FD = dyn_cast<FunctionDecl>(R->Old);
  if (FD && !(FD->isFunctionTemplateSpecialization() &&
              FD->getTemplateSpecializationKind() ==
                  TSK_ExplicitSpecialization))
    FD = nullptr;
  if (FD) {
    // Its body was skipped (a skipped body counts as a definition).
    FD->setHasSkippedBody(false);
    FD->setWillHaveBody(false);
  }
  if (FD && !(Begin + 2 < Toks.size() && Toks[Begin].is(tok::kw_template) &&
              Toks[Begin + 1].is(tok::less))) {
    SourceLocation Loc = Toks[Begin].getLocation();
    Token Head[3];
    for (Token &T : Head) {
      T.startToken();
      T.setLocation(Loc);
    }
    Head[0].setKind(tok::kw_template);
    Head[0].setIdentifierInfo(P.PP.getIdentifierInfo("template"));
    Head[1].setKind(tok::less);
    Head[2].setKind(tok::greater);
    Toks.insert(Toks.begin() + Begin, std::begin(Head), std::end(Head));
    End += 3;
  }
  Toks.insert(Toks.begin() + Begin, Prefix.begin(), Prefix.end());
  P.PP.relocateInjectedTokens(Toks, SourceRange(R->Site),
                              SrcMgr::ExpansionKind::Injection);
  if (End + Prefix.size() < Toks.size()) {
    diagnoseAfterStatementDeclaration(
        Toks[End + Prefix.size()],
        (Suffix.empty() ? P.Tok : Suffix.front()).getKind());
    Toks.resize(End + Prefix.size());
  }
  prepareInjectedTokens(Toks);
  PendingReplacementPrefix.clear();
  for (unsigned I = 0; I != Prefix.size(); ++I)
    PendingReplacementPrefix.push_back(Toks[Begin + I].getLocation());
  Begin += Prefix.size();
  // The declaration that begins at this token takes the replacement.
  PendingReplacementAt = Toks[Begin].getLocation();
  PendingReplacement = std::move(R);
  Preprocessor::CurrentTokenMark Mark = P.PP.markCurrentToken(P.Tok);
  Toks.append(Suffix.begin(), Suffix.end());
  Toks.push_back(P.Tok);
  spliceTokens(Mark, Toks);
}

void TokenInjectionParser::diagnoseAfterStatementDeclaration(
    const Token &T, tok::TokenKind End) {
  if (End == tok::semi && T.is(tok::semi))
    P.Diag(T, diag::err_extraneous_token_before_semi) << ";";
  else
    P.Diag(T, diag::err_expected) << End;
}

bool TokenInjectionParser::endStatementDeclaration(
    std::optional<DecoratedDeclaration> &D, std::optional<Token> After) {
  if (!D)
    return false;
  if (After)
    D->Suffix.push_back(*After);
  D.reset();
  return PendingReplacement != nullptr;
}

//===----------------------------------------------------------------------===//
// Default arguments (std::meta::set_initializer on parameters)
//===----------------------------------------------------------------------===//

bool TokenInjectionParser::defersDefaultArguments(const Declarator &D) {
  DecoratedDeclaration *DD = PendingDecorated;
  if (!DD || DD->Taken || DD->Decorators.empty() || DD->SawFunctionDeclarator)
    return false;
  if (D.getContext() != DeclaratorContext::File &&
      D.getContext() != DeclaratorContext::Block)
    return false;
  // Only the first: the declarator of the declared function comes before
  // those of its parameters and of what its body declares.
  DD->SawFunctionDeclarator = true;
  DD->DefaultArgumentsDeferred =
      D.isFunctionDeclaratorAFunctionDeclaration() &&
      !D.getDeclSpec().isFriendSpecified() &&
      D.getDeclSpec().getStorageClassSpec() != DeclSpec::SCS_typedef;
  return DD->DefaultArgumentsDeferred;
}

void TokenInjectionParser::recordUnparsedDefaultArgument(
    Decl *Param, const CachedTokens &Toks) {
  auto *PVD = dyn_cast_or_null<ParmVarDecl>(Param);
  if (!PVD || Toks.empty())
    return;
  ArrayRef<Token> After(Toks);
  if (After.front().is(tok::equal))
    After = After.drop_front();
  P.Actions.TokenInjection().decorators().recordUnparsedDefaultArgument(
      PVD, TokenSequence::create(P.Actions.Context, After));
}

void TokenInjectionParser::deferDefaultArgument(
    Decl *Param, std::unique_ptr<CachedTokens> Toks) {
  if (DecoratedDeclaration *DD = PendingDecorated)
    DD->DeferredDefaultArgs.emplace_back(Param, std::move(Toks));
}

void TokenInjectionParser::parseDeferredDefaultArguments(
    DecoratedDeclaration &D, Decl *Entity) {
  if (!D.DefaultArgumentsDeferred)
    return;
  D.DefaultArgumentsDeferred = false;
  DeferredDefaultArguments Deferred = std::move(D.DeferredDefaultArgs);
  parseDefaultArguments(Entity, Deferred);
}

void TokenInjectionParser::deferParameterDefaultArgument(
    Decl *Param, std::unique_ptr<CachedTokens> Toks) {
  ParameterDefaultArgs.emplace_back(Param, std::move(Toks));
}

void TokenInjectionParser::moveParameterDefaultArgument(
    const ParmVarDecl *From, ArrayRef<ParmVarDecl *> To) {
  auto It = llvm::find_if(ParameterDefaultArgs,
                          [&](const auto &W) { return W.first == From; });
  if (It == ParameterDefaultArgs.end())
    return;
  std::unique_ptr<CachedTokens> Toks = std::move(It->second);
  ParameterDefaultArgs.erase(It);
  for (ParmVarDecl *Param : To)
    ParameterDefaultArgs.emplace_back(
        Param, Toks ? std::make_unique<CachedTokens>(*Toks) : nullptr);
}

void TokenInjectionParser::parseParameterDefaultArguments(FunctionDecl *FD) {
  DeferredDefaultArguments Deferred;
  llvm::erase_if(ParameterDefaultArgs, [&](auto &Waiting) {
    if (!llvm::is_contained(FD->parameters(), Waiting.first))
      return false;
    Deferred.push_back(std::move(Waiting));
    return true;
  });
  if (Deferred.empty())
    return;
  Decl *Entity = FD;
  if (FunctionTemplateDecl *FT = FD->getDescribedFunctionTemplate())
    Entity = FT;
  parseDefaultArguments(Entity, Deferred);
}

void TokenInjectionParser::parseDefaultArguments(
    Decl *Entity, DeferredDefaultArguments &Deferred) {
  FunctionDecl *FD = Entity ? Entity->getAsFunction() : nullptr;
  if (!FD || FD->isInvalidDecl())
    return;
  // As for a member function at the end of its class: every parameter in
  // order, with its written default argument, or the one set_initializer
  // gave (takeSetDefaultArgument).
  SemaDecorator &SD = P.Actions.TokenInjection().decorators();
  Parser::LateParsedMethodDeclaration LM(&P, Entity);
  bool Any = false;
  for (ParmVarDecl *PVD : FD->parameters()) {
    std::unique_ptr<CachedTokens> Toks;
    for (auto &[Param, T] : Deferred)
      if (Param == PVD)
        Toks = std::move(T);
    Any |= Toks || SD.getSetInitializer(PVD);
    LM.DefaultArgs.push_back(
        Parser::LateParsedDefaultArgument(PVD, std::move(Toks)));
  }
  if (!Any)
    return;
  // In the context of the declaration (a definition's decorators run in its
  // body scope).
  Sema::ContextRAII InContext(P.Actions, FD->getDeclContext());
  P.ParseLexedMethodDeclaration(LM);
}

void TokenInjectionParser::takeSetDefaultArgument(
    ParmVarDecl *Param, std::unique_ptr<CachedTokens> &Toks) {
  std::optional<SemaDecorator::GivenCode> G =
      P.Actions.TokenInjection().decorators().getSetInitializer(Param);
  if (G) {
    if (G->Tokens->empty()) {
      Toks.reset();
      // Written in its class and removed.
      if (Param->hasUnparsedDefaultArg())
        Param->setDefaultArg(nullptr);
    } else {
      Toks = std::make_unique<CachedTokens>();
      takeSetInitializer(Param, *Toks);
    }
  }
  // The default arguments of a decorated declaration are not part of it
  // while its decorators run: one for a parameter that has one from an
  // earlier declaration is diagnosed now, at the declaration.
  if (Toks && Param->hasInheritedDefaultArg()) {
    P.Diag(cast<Decl>(Param->getDeclContext())->getLocation(),
           diag::err_param_default_argument_redefinition);
    if (G)
      P.Diag(G->Site, diag::note_ti_expansion)
          << static_cast<unsigned>(SrcMgr::ExpansionKind::SetInitializer) - 1
          << "";
    Toks.reset();
  }
}

void TokenInjectionParser::noteSetDefaultArguments(Decl *Method) {
  const FunctionDecl *FD = Method ? Method->getAsFunction() : nullptr;
  if (!FD)
    return;
  SemaDecorator &SD = P.Actions.TokenInjection().decorators();
  for (const ParmVarDecl *PVD : FD->parameters())
    if (std::optional<SemaDecorator::GivenCode> G = SD.getSetInitializer(PVD))
      P.Diag(G->Site, diag::note_ti_expansion)
          << static_cast<unsigned>(SrcMgr::ExpansionKind::SetInitializer) - 1
          << "";
}

void TokenInjectionParser::recordDeclarationTokens(
    const DecoratedDeclaration &D, const Decl *Entity) {
  TokenRecorder *R = P.Actions.TokenInjection().getTokenRecorder();
  if (!R || !D.FirstToken || !Entity)
    return;
  // The tokens end before the current token, which the recorder has (as in
  // onTokensOf); at the end of a token stream, with the last token consumed.
  std::optional<unsigned> End;
  if (P.Tok.isNot(tok::eof))
    End = R->find(P.Tok.getLocation());
  if (!End)
    if (std::optional<unsigned> Last = R->find(P.PrevTokLocation))
      End = *Last + 1;
  if (!End || *End <= *D.FirstToken)
    return;
  // The key: the canonical declaration of the entity, of the templated
  // declaration of a template (TokenRecorder::Part::Declaration).
  if (const auto *TD = dyn_cast<TemplateDecl>(Entity))
    if (const Decl *Pattern = TD->getTemplatedDecl())
      Entity = Pattern;
  R->setPart(TokenRecorder::Part::Declaration, Entity->getCanonicalDecl(),
             {*D.FirstToken, *End - 1});
}

//===----------------------------------------------------------------------===//
// Hooks
//===----------------------------------------------------------------------===//

TokenInjectionParser::BodyAction
TokenInjectionParser::onFunctionBodyStart(Decl *FnDecl, CachedTokens &Body) {
  DecoratedDeclaration *D = PendingDecorated;
  if (!D || D->Taken || !FnDecl)
    return keepOutOfClassBody(FnDecl, Body);
  if (!D->hasWork() || FnDecl->isInvalidDecl()) {
    takeAndRunDecorators(*D, FnDecl);
    return keepOutOfClassBody(FnDecl, Body);
  }
  // The written body, cached as for a member function defined in its class:
  // the decorators read it (function_body_of) and may replace it.
  // The declaration as written ends before the body.
  recordDeclarationTokens(*D, FnDecl);
  SourceLocation First = P.Tok.getLocation();
  if (!storeFunctionBody(Body)) {
    // The error is reported; the decorators run, the body is dropped.
    takeAndRunDecorators(*D, FnDecl, /*RecordTokens=*/false);
    return BodyAction::Input;
  }
  FunctionDecl *FD = FnDecl->getAsFunction();
  if (FD)
    onTokensOf(TokenRecorder::Part::FunctionBody, FD, First);
  takeAndRunDecorators(*D, FnDecl, /*RecordTokens=*/false);
  // A replaced function is not defined: its body is not parsed.
  if (P.Actions.TokenInjection().decorators().isReplaced(FnDecl)) {
    Body.clear();
    return BodyAction::Skip;
  }
  if (FD) {
    takeSetBody(FD, Body);
    if (FD->isOutOfLine())
      keepWrittenBody(FD, Body);
  }
  return Body.empty() ? BodyAction::Input : BodyAction::Cached;
}

bool TokenInjectionParser::storeFunctionBody(CachedTokens &Body) {
  bool Try = P.Tok.is(tok::kw_try);
  if (P.ConsumeAndStoreFunctionPrologue(Body)) {
    Body.clear();
    P.SkipMalformedDecl();
    return false;
  }
  P.ConsumeAndStoreUntil(tok::r_brace, Body, /*StopAtSemi=*/false);
  if (Try)
    while (P.Tok.is(tok::kw_catch)) {
      P.ConsumeAndStoreUntil(tok::l_brace, Body, /*StopAtSemi=*/false);
      P.ConsumeAndStoreUntil(tok::r_brace, Body, /*StopAtSemi=*/false);
    }
  return true;
}

TokenInjectionParser::BodyAction
TokenInjectionParser::keepOutOfClassBody(Decl *FnDecl, CachedTokens &Body) {
  FunctionDecl *FD = FnDecl ? FnDecl->getAsFunction() : nullptr;
  if (!FD || !FD->isOutOfLine() || FD->isInvalidDecl() ||
      llvm::none_of(FD->parameters(), [](const ParmVarDecl *Param) {
        return Param->hasAttr<TIParameterRewriteAttr>();
      }))
    return BodyAction::Input;
  if (!storeFunctionBody(Body))
    return BodyAction::Input;
  keepWrittenBody(FD, Body);
  return BodyAction::Cached;
}

bool TokenInjectionParser::onDeletedOrDefaulted(Decl *FnDecl) {
  DecoratedDeclaration *D = PendingDecorated;
  if (!D || D->Taken || !FnDecl)
    return false;
  // A member declared so is marked deleted or defaulted with its
  // declaration; while its decorators run it is not yet.
  FunctionDecl *FD = FnDecl->getAsFunction();
  bool Deleted = FD && FD->isDeletedAsWritten();
  bool Defaulted = FD && FD->isDefaulted();
  if (FD) {
    FD->setDeletedAsWritten(false);
    FD->setDefaulted(false);
  }
  takeAndRunDecorators(*D, FnDecl);
  const SemaDecorator &SD = P.Actions.TokenInjection().decorators();
  if (SD.isReplaced(FnDecl) || (FD && SD.getSetBody(FD)))
    return true;
  if (FD) {
    FD->setDeletedAsWritten(Deleted);
    FD->setDefaulted(Defaulted);
  }
  return false;
}

/// The ctor-initializer at the start of the function body \p Body (after a
/// 'try'): the range [Begin, End) from its ':' to the '{' of the
/// compound-statement; empty if there is none. Each mem-initializer is an id
/// (perhaps qualified or a template-id) followed by a parenthesized or
/// braced list and perhaps '...'; they are separated by ','.
static std::pair<unsigned, unsigned> ctorInitializer(ArrayRef<Token> Body) {
  unsigned I = !Body.empty() && Body[0].is(tok::kw_try) ? 1 : 0;
  if (I >= Body.size() || Body[I].isNot(tok::colon))
    return {I, I};
  unsigned Begin = I++;
  while (I < Body.size()) {
    // The mem-initializer-id, up to its list.
    while (I < Body.size() && !Body[I].isOneOf(tok::l_paren, tok::l_brace))
      ++I;
    if (I == Body.size())
      break;
    // The list, balanced.
    unsigned Depth = 0;
    do {
      if (Body[I].isOneOf(tok::l_paren, tok::l_brace, tok::l_square))
        ++Depth;
      else if (Body[I].isOneOf(tok::r_paren, tok::r_brace, tok::r_square))
        --Depth;
      ++I;
    } while (I < Body.size() && Depth);
    if (I < Body.size() && Body[I].is(tok::ellipsis))
      ++I;
    if (I < Body.size() && Body[I].is(tok::comma)) {
      ++I;
      continue;
    }
    break;
  }
  return {Begin, I};
}

void TokenInjectionParser::applyGivenCode(Decl *D) {
  // A member function declared in its class whose default arguments do not
  // wait for its end yet, to which its decorators gave some: they are
  // parsed there.
  if (FunctionDecl *FD = D ? D->getAsFunction() : nullptr;
      FD && !FD->isInvalidDecl() && !P.ClassStack.empty() &&
      FD->getLexicalDeclContext() == P.Actions.CurContext &&
      FD->getFriendObjectKind() == Decl::FOK_None) {
    SemaDecorator &SD = P.Actions.TokenInjection().decorators();
    bool Given = false, Waits = false;
    for (const ParmVarDecl *PVD : FD->parameters()) {
      Given |= SD.getSetInitializer(PVD).has_value();
      Waits |= PVD->hasUnparsedDefaultArg();
    }
    if (const auto *FPT = FD->getType()->getAs<FunctionProtoType>())
      Waits |= FPT->getExceptionSpecType() == EST_Unparsed;
    if (Given && !Waits) {
      auto *LM = new Parser::LateParsedMethodDeclaration(&P, D);
      for (ParmVarDecl *PVD : FD->parameters())
        LM->DefaultArgs.push_back(Parser::LateParsedDefaultArgument(PVD));
      P.getCurrentClass().LateParsedDeclarations.push_back(LM);
    }
  }
  if (auto *Field = dyn_cast_or_null<FieldDecl>(D)) {
    std::optional<SemaDecorator::GivenCode> G =
        P.Actions.TokenInjection().decorators().getSetInitializer(Field);
    if (!G || G->Tokens->empty() || Field->isInvalidDecl() ||
        Field->hasInClassInitializer() || P.ClassStack.empty())
      return;
    // ParseLexedMemberInitializer takes the tokens.
    Field->addInClassInitializer(G->Tokens->tokens().front().is(tok::equal)
                                     ? ICIS_CopyInit
                                     : ICIS_ListInit);
    cast<CXXRecordDecl>(Field->getParent())->addedInClassInitializer(Field);
    P.getCurrentClass().LateParsedDeclarations.push_back(
        new Parser::LateParsedMemberInitializer(&P, Field));
    return;
  }
  // A function template given its body by a decorator before its head: the
  // body of the template, instantiated for each specialization.
  auto *FTD = dyn_cast_or_null<FunctionTemplateDecl>(D);
  auto *FD = FTD ? FTD->getTemplatedDecl() : dyn_cast_or_null<FunctionDecl>(D);
  if (!FD || FD->isInvalidDecl() || FD->willHaveBody() || FD->isDefined() ||
      (!FTD && FD->getDescribedFunctionTemplate()) ||
      !P.Actions.TokenInjection().decorators().getSetBody(FD))
    return;
  // A member declared in its class: parsed with the bodies of the member
  // functions defined there, at the end of the outermost class. Defined in
  // its class, it is inline, as with a written body ([dcl.inline]).
  if (!P.ClassStack.empty() && FD->getDeclContext() == P.Actions.CurContext) {
    FD->setImplicitlyInline();
    auto *LM = new Parser::LexedMethod(&P, FD);
    takeSetBody(FD, LM->Toks);
    P.getCurrentClass().LateParsedDeclarations.push_back(LM);
    P.Actions.CheckForFunctionRedefinition(FD);
    FD->setWillHaveBody(true);
    return;
  }
  // Otherwise at once, after the declaration, in its lexical context (an
  // export declaration ends before the decorators run).
  Parser::LexedMethod LM(&P, FD);
  takeSetBody(FD, LM.Toks);
  P.Actions.CheckForFunctionRedefinition(FD);
  std::optional<Sema::ContextRAII> InExport;
  if (DeclContext *LDC = (FTD ? (Decl *)FTD : FD)->getLexicalDeclContext();
      LDC != P.Actions.CurContext && isa<ExportDecl>(LDC))
    InExport.emplace(P.Actions, LDC, /*NewThisContext=*/false);
  P.ParseLexedMethodDef(LM);
}

bool TokenInjectionParser::takeSetBody(const FunctionDecl *FD,
                                       CachedTokens &Body) {
  std::optional<SemaDecorator::GivenCode> B =
      P.Actions.TokenInjection().decorators().getSetBody(FD);
  if (!B)
    return false;
  SmallVector<Token, 32> Toks(B->Tokens->tokens());
  // The body is at the declaration: where the body it replaces begins, or at
  // the end of a declaration without one. (The call of set_body, in the
  // decorator, is elsewhere: the declaration's range would end before it
  // begins.)
  SourceLocation At = !Body.empty() && Body.front().getLocation().isValid()
                          ? Body.front().getLocation()
                          : FD->getEndLoc();
  P.PP.relocateInjectedTokens(Toks, SourceRange(At.isValid() ? At : B->Site),
                              SrcMgr::ExpansionKind::SetBody);
  // Value and entity tokens become what designates them, as for every
  // injection.
  prepareInjectedTokens(Toks);
  // A constructor body without a ctor-initializer keeps the written one
  // (after the 'try' of a function-try-block).
  SmallVector<Token, 32> Init;
  if (isa<CXXConstructorDecl>(FD) && !Toks.empty() &&
      Toks.front().isNot(tok::colon)) {
    auto [Begin, End] = ctorInitializer(Body);
    Init.append(Body.begin() + Begin, Body.begin() + End);
  }
  Body.clear();
  unsigned Rest = 0;
  if (!Init.empty() && Toks.front().is(tok::kw_try)) {
    Body.push_back(Toks.front());
    Rest = 1;
  }
  Body.append(Init.begin(), Init.end());
  Body.append(Toks.begin() + Rest, Toks.end());
  return true;
}

bool TokenInjectionParser::takeSetInitializer(const Decl *D,
                                              CachedTokens &Init) {
  std::optional<SemaDecorator::GivenCode> G =
      P.Actions.TokenInjection().decorators().getSetInitializer(D);
  if (!G)
    return false;
  SmallVector<Token, 32> Toks(G->Tokens->tokens());
  // At the declaration, as for set_body.
  SourceLocation At = !Init.empty() && Init.front().getLocation().isValid()
                          ? Init.front().getLocation()
                          : D->getEndLoc();
  P.PP.relocateInjectedTokens(Toks, SourceRange(At.isValid() ? At : G->Site),
                              SrcMgr::ExpansionKind::SetInitializer);
  // Value and entity tokens become what designates them, as for every
  // injection.
  prepareInjectedTokens(Toks);
  Init.assign(Toks.begin(), Toks.end());
  return true;
}

TokenInjectionParser::InitAction
TokenInjectionParser::onInitializerStart(Decl *ThisDecl) {
  // The variable of an at_runtime entry (emitAtRuntime) is implicit from
  // its declaration on: members_of leaves it out, also in its statements.
  if (auto *VD = dyn_cast_or_null<VarDecl>(ThisDecl);
      VD && AtRuntimeVariable && VD->getIdentifier() == AtRuntimeVariable) {
    VD->setImplicit();
    AtRuntimeVariable = nullptr;
    return InitAction::None;
  }
  if (!P.getLangOpts().Decorators)
    return InitAction::None;
  DecoratedDeclaration *D = PendingDecorated;
  if (!D || D->Taken || !ThisDecl)
    return InitAction::None;
  auto *VD = dyn_cast<VarDecl>(ThisDecl);
  if (!VD || isa<ParmVarDecl>(VD))
    return InitAction::None;
  Decl *Entity = VD;
  if (VarTemplateDecl *VT = VD->getDescribedVarTemplate())
    Entity = VT;
  if (!D->hasWork() || VD->isInvalidDecl()) {
    takeAndRunDecorators(*D, Entity);
    return InitAction::None;
  }
  // The declaration as written ends before the initializer, which is
  // cached: the decorators may replace it (std::meta::set_initializer).
  recordDeclarationTokens(*D, VD);
  SourceLocation First = P.Tok.getLocation();
  CachedTokens Init;
  if (P.Tok.is(tok::equal)) {
    Init.push_back(P.Tok);
    P.ConsumeToken();
    // In a statement place the initializer ends at the ')' or ';'
    // that ends the declaration there.
    if (D->Site == DecoratorSite::Statement)
      P.ConsumeAndStoreUntil(tok::r_paren, tok::semi, Init,
                             /*StopAtSemi=*/false, /*ConsumeFinalToken=*/false);
    else
      P.ConsumeAndStoreInitializer(Init, CachedInitKind::DefaultInitializer);
  } else if (P.Tok.is(tok::l_paren) && !VD->getLexicalDeclContext()->isRecord()) {
    Init.push_back(P.Tok);
    P.ConsumeParen();
    P.ConsumeAndStoreUntil(tok::r_paren, Init, /*StopAtSemi=*/false);
  } else if (P.Tok.is(tok::l_brace) && P.getLangOpts().CPlusPlus11) {
    Init.push_back(P.Tok);
    P.ConsumeBrace();
    P.ConsumeAndStoreUntil(tok::r_brace, Init, /*StopAtSemi=*/false);
  }
  bool Written = !Init.empty();
  if (Written)
    onTokensOf(TokenRecorder::Part::Initializer, VD, First);
  // A static data member declared in its class without 'inline' and without
  // an initializer gets none from its decorators: an initializer belongs to
  // its definition outside the class.
  bool Pending = Written || !VD->isStaticDataMember() ||
                 !VD->getLexicalDeclContext()->isRecord() || VD->isInline();
  takeAndRunDecorators(*D, Entity, /*RecordTokens=*/false, Pending);
  // A replaced variable is not initialized: its initializer is not parsed.
  if (P.Actions.TokenInjection().decorators().isReplaced(VD))
    return InitAction::Skip;
  if (!takeSetInitializer(VD, Init) && !Written)
    return InitAction::None;
  InitializerErrors.push_back(P.Diags.getNumErrors());
  SourceLocation End =
      Init.empty() ? P.Tok.getLocation() : Init.back().getEndLoc();
  Init.push_back(Token::createEof(End, VD));
  Init.push_back(P.Tok);
  // The stream owns a copy: Init dies with this call.
  auto Buffer = std::make_unique<Token[]>(Init.size());
  std::copy(Init.begin(), Init.end(), Buffer.get());
  P.PP.EnterTokenStream(std::move(Buffer), Init.size(),
                        /*DisableMacroExpansion=*/true, /*IsReinject=*/true);
  P.ConsumeAnyToken(/*ConsumeCodeCompletionTok=*/true);
  return InitAction::Entered;
}

void TokenInjectionParser::onInitializerEnd(Decl *D, SourceLocation InitStart,
                                            bool Entered) {
  if (!Entered) {
    // The initializer as written (std::meta::initializer_tokens_of); that of
    // a decorated variable is recorded before its decorators run.
    if (isa_and_nonnull<VarDecl>(D) && !isa<ParmVarDecl>(D))
      onTokensOf(TokenRecorder::Part::Initializer, D, InitStart);
    return;
  }
  unsigned ErrorsBefore = InitializerErrors.pop_back_val();
  std::optional<SemaDecorator::GivenCode> G =
      P.Actions.TokenInjection().decorators().getSetInitializer(D);
  if (P.Tok.isNot(tok::eof) && G)
    P.Diag(P.Tok, diag::err_ti_unexpected_injected_token);
  while (P.Tok.isNot(tok::eof))
    P.ConsumeAnyToken();
  if (P.Tok.getEofData() == D)
    P.ConsumeAnyToken();
  // A removed initializer has no tokens to point to: what its removal made
  // ill-formed is noted at the call of set_initializer.
  if (G && G->Tokens->empty() && P.Diags.getNumErrors() != ErrorsBefore)
    P.Diag(G->Site, diag::note_ti_expansion)
        << static_cast<unsigned>(SrcMgr::ExpansionKind::SetInitializer) - 1
        << "";
}

void TokenInjectionParser::onInitDeclaratorEnd(Decl *D) {
  DecoratedDeclaration *DD = PendingDecorated;
  if (!DD || DD->Taken || !D)
    return;
  // A template is decorated as a whole, at the end of its declaration; a
  // friend declaration is diagnosed there.
  if (auto *FD = dyn_cast<FunctionDecl>(D)) {
    if (FD->getDescribedFunctionTemplate() ||
        FD->getFriendObjectKind() != Decl::FOK_None ||
        isa<CXXDeductionGuideDecl>(FD))
      return;
  } else if (auto *VD = dyn_cast<VarDecl>(D)) {
    if (isa<ParmVarDecl>(VD) || VD->getDescribedVarTemplate())
      return;
  } else {
    return;
  }
  takeAndRunDecorators(*DD, D);
}

void TokenInjectionParser::onExplicitInstantiation() {
  DecoratedDeclaration *D = PendingDecorated;
  if (!D || D->Taken || (D->Decorators.empty() && D->PreOps.empty()))
    return;
  P.Diag(D->AtLoc, diag::err_ti_decorator_no_entity) << 3;
  D->Decorators.clear();
  D->PreOps.clear();
}

void TokenInjectionParser::onSecondDeclarator(SourceLocation CommaLoc) {
  DecoratedDeclaration *D = PendingDecorated;
  if (!D || D->DiagnosedSecondDeclarator || D->Decorators.empty())
    return;
  D->DiagnosedSecondDeclarator = true;
  P.Diag(P.Tok.getLocation(), diag::err_ti_decorated_multiple_declarators);
}

TokenInjectionParser::ClassBody::ClassBody(TokenInjectionParser &TIP,
                                           Decl *TagDecl)
    : TIP(TIP), TagDecl(TagDecl),
      Saved(std::exchange(TIP.PendingDecorated, nullptr)) {
  // The class-specifier of a decorated declaration takes its decorators
  // when its member-specification begins; they run at its '}'.
  if (Saved && !Saved->Taken && TagDecl && !TagDecl->isInvalidDecl()) {
    Saved->Taken = TagDecl;
    Took = Saved;
    if (Took->Replacing &&
        !TIP.P.Actions.TokenInjection().decorators().checkReplacement(
            *Took->Replacing, TagDecl))
      Took->Replacing.reset();
  }
}

void TokenInjectionParser::ClassBody::end(AccessSpecifier AS) {
  // A class with an erroneous member still runs its decorators: the bodies
  // after an erroneous member see what add_members added.
  if (!TagDecl || (TagDecl->isInvalidDecl() && !isa<CXXRecordDecl>(TagDecl)))
    return;
  Parser &P = TIP.P;
  SemaDecorator &SD = P.Actions.TokenInjection().decorators();
  SemaDecorator::RunContext Ctx;
  Ctx.AtClassEnd = true;
  Ctx.Access = AS;
  // The class's own decorators, then its work queue (on_class_completing,
  // on_derived of its bases), before its completion.
  if (Took && Took->hasWork()) {
    TIP.recordDeclarationTokens(*Took, TagDecl);
    // (A local class in a body read for a specialization is instantiated
    // where it is read: SemaTokenInjection::instantiateDecoratedLocalInRead.)
    // (Those of a partial specialization run once, here.)
    if (Took->PerSpecialization &&
        !isa<ClassTemplatePartialSpecializationDecl>(TagDecl)) {
      // They run on each specialization while it is instantiated, from the
      // pattern (SemaDecorator::runAtClassInstantiation).
      Decl *Pattern = TagDecl;
      if (auto *CT = dyn_cast<ClassTemplateDecl>(TagDecl))
        Pattern = CT->getTemplatedDecl();
      // Those that ran on the tokens ran once.
      SD.applyOperations(Pattern, Ctx, Took->PreOps);
      if (Took->Decorators.empty())
        return;
      if (!SD.attach(Pattern, Took->Decorators, Took->AtLoc,
                     /*PerSpecialization=*/true,
                     Took->Site == DecoratorSite::AfterTemplateHead))
        return;
      return;
    }
    if (!Took->Decorators.empty() &&
        !SD.attach(TagDecl, Took->Decorators, Took->AtLoc,
                   /*PerSpecialization=*/false, /*AfterTemplateHead=*/false))
      return;
    SD.run(TagDecl, Ctx, Took->Replacing.get(), Took->PreOps);
    // A replaced class runs no work queue: its hooks went to the
    // replacement.
    if (SD.isReplaced(TagDecl))
      return;
  }
  if (auto *RD = dyn_cast<CXXRecordDecl>(TagDecl)) {
    SD.runWorkQueue(RD, Ctx);
    SD.removeDiscardedMembers(RD);
  }
}

TokenInjectionParser::ClassBody::~ClassBody() {
  TIP.PendingDecorated = Saved;
}
