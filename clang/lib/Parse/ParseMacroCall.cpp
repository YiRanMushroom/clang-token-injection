//===--- ParseMacroCall.cpp - Raw-token macro calls in the token stream ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the macro-call splice sites of the token injection
// extension: a raw-token macro call name!(...) met where the parser chooses a
// production is replaced by its expansion in the token stream, and the parser
// goes on with the expansion's first token. GCC's model: the call is evaluated
// once, at the first parse that reaches it, and the expansion stays in the
// token stream whatever a tentative parse around it decides
// (recon/clang/spikes/spike-a-backtracking.md).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/TokenSequence.h"
#include "clang/Basic/DiagnosticParse.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Parse/TokenInjectionParser.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/SemaTokenInjection.h"

using namespace clang;

void TokenInjectionParser::spliceTokens(Preprocessor::CurrentTokenMark Begin,
                                        ArrayRef<Token> Expansion) {
  P.PP.SpliceTokens(Begin, Expansion);
  P.ConsumeAnyToken();
}

bool TokenInjectionParser::spliceTestMacroCall() {
  SourceLocation CallLoc = P.Tok.getLocation();
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  P.ConsumeToken(); // name
  P.ConsumeToken(); // '!'
  P.ConsumeParen();
  CachedTokens Args;
  if (!P.ConsumeAndStoreUntil(tok::r_paren, Args, /*StopAtSemi=*/false,
                              /*ConsumeFinalToken=*/false)) {
    // At the end of the file: nothing to splice.
    P.Diag(P.Tok, diag::err_expected) << tok::r_paren;
    return true;
  }
  if (!EvaluatedTestCalls.insert(CallLoc).second)
    P.Diag(CallLoc, diag::err_ti_test_hook_failed)
        << "the macro call is evaluated a second time";
  spliceTokens(Begin, Args);
  return true;
}

bool TokenInjectionParser::spliceStressRun() {
  if (P.Tok.is(tok::annot_cxxscope) && P.NextToken().isNot(tok::identifier))
    return false;
  if (!StressedRuns.insert(P.Tok.getLocation()).second)
    return false;
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  SmallVector<Token, 4> Run{P.Tok};
  if (P.Tok.is(tok::annot_cxxscope)) {
    P.ConsumeAnnotationToken();
    Run.push_back(P.Tok);
  }
  while (P.NextToken().isOneOf(tok::coloncolon, tok::period, tok::arrow) &&
         P.GetLookAheadToken(2).is(tok::identifier)) {
    P.ConsumeToken();
    Run.push_back(P.Tok);
    P.ConsumeToken();
    Run.push_back(P.Tok);
  }
  spliceTokens(Begin, Run);
  return true;
}


/// The closing bracket of the opening bracket \p K, or tok::unknown.
static tok::TokenKind closerOf(tok::TokenKind K) {
  switch (K) {
  case tok::l_paren:
    return tok::r_paren;
  case tok::l_square:
    return tok::r_square;
  case tok::l_brace:
    return tok::r_brace;
  default:
    return tok::unknown;
  }
}

/// GCC's limit on expansions in expansions (a macro that expands to itself).
static constexpr unsigned MaxMacroCallDepth = 256;

/// The number of macro-call expansions \p Loc is in.
static unsigned macroCallDepth(const SourceManager &SM, SourceLocation Loc) {
  unsigned Depth = 0;
  for (; Loc.isMacroID(); Loc = SM.getImmediateMacroCallerLoc(Loc)) {
    if (SM.isMacroArgExpansion(Loc))
      continue;
    if (SM.getSLocEntry(SM.getFileID(Loc)).getExpansion().getKind() ==
        SrcMgr::ExpansionKind::MacroCall)
      ++Depth;
  }
  return Depth;
}

/// The token \p I tokens after the parser's current token (0: the current
/// token).
static const Token &peekToken(Parser &P, unsigned I) {
  return I == 0 ? P.getCurToken() : P.GetLookAheadToken(I);
}

/// Whether the tokens from the \p I-th one on are the name of a macro call,
/// [::] (identifier ::)* identifier ! bracket, the qualifier possibly
/// annotated already; \p NameIdx receives the index of the identifier.
static bool macroCallName(Parser &P, unsigned I, unsigned *NameIdx = nullptr) {
  if (peekToken(P, I).isOneOf(tok::annot_cxxscope, tok::coloncolon))
    ++I;
  while (peekToken(P, I).is(tok::identifier) &&
         peekToken(P, I + 1).is(tok::coloncolon))
    I += 2;
  if (!peekToken(P, I).is(tok::identifier) ||
      !peekToken(P, I + 1).is(tok::exclaim) ||
      closerOf(peekToken(P, I + 2).getKind()) == tok::unknown)
    return false;
  if (NameIdx)
    *NameIdx = I;
  return true;
}

//===----------------------------------------------------------------------===//
// One macro call
//===----------------------------------------------------------------------===//

/// The parser of one raw-token macro call, plain (name!(...)) or with a
/// receiver (obj.name!(...)): its name and arguments, its evaluation, and the
/// splice of its expansion over the call and what precedes it from a mark.
class TokenInjectionParser::MacroCallParser {
public:
  explicit MacroCallParser(TokenInjectionParser &TIP) : TIP(TIP), P(TIP.P) {}

  /// Parses the call from its name: [qualifier] name ! bracket arguments.
  /// The qualifier, if any, is an annotation already. The current token
  /// becomes the closing bracket (or the end of the file).
  void parseFromName();

  /// A receiver call: the current token is the '.' or '->' after the
  /// receiver, which starts with the token at \p Start, and \p Object is
  /// the parsed receiver. Parses the call; if the receiver is valid,
  /// evaluates it into \p Seq (null if it is erroneous) and returns true.
  /// An invalid receiver makes the call erroneous without evaluating it:
  /// the call is consumed and the result is false (one diagnostic, the
  /// receiver's; GCC reports the receiver twice, KNOWN_ISSUES 64).
  bool parseReceiverCall(SourceLocation Start, ExprResult Object,
                         const TokenSequence *&Seq);

  /// Evaluates the parsed call through SemaTokenInjection::ActOnMacroCall;
  /// null if it is erroneous.
  const TokenSequence *
  evaluate(const SemaTokenInjection::MacroReceiver *Receiver);

  /// Replaces the tokens from \p Begin through the call by the expansion
  /// \p Seq, or by what an erroneous call (\p Seq null) leaves at \p Site.
  void splice(Preprocessor::CurrentTokenMark Begin, MacroCallSite Site,
              const TokenSequence *Seq);

  /// The receiver call at the start of a statement or declaration (GCC M7,
  /// cp_parser_receiver_macro_in_place): finds the candidate '.' or '->'
  /// from the current token into \p SC (false if there is none).
  static bool findStatementCall(TokenInjectionParser &TIP, StatementCall &SC);

  /// Parses the expression that starts at the current token, stopping at
  /// the call \p SC if the postfix-expression that starts there reaches it.
  static ExprResult parseUpToStatementCall(TokenInjectionParser &TIP,
                                           StatementCall &SC);

  /// A receiver call at the start of a declaration, member-declaration or
  /// type-specifier-seq (spliceMacroCall()).
  static bool spliceLeadingReceiverCall(TokenInjectionParser &TIP,
                                        MacroCallSite Site);

private:
  TokenInjectionParser &TIP;
  Parser &P;
  CXXScopeSpec SS;
  IdentifierInfo *Name = nullptr;
  SourceLocation NameLoc;
  SmallVector<Token, 32> Args;
  SourceRange CallRange;
  bool Balanced = true;
  /// An unterminated argument takes the rest of the file, as in GCC; the
  /// call is then erroneous like any other.
  bool Unterminated = false;
};

/// The receiver call that onExpressionStatement() (or a declaration site)
/// has chosen: the first token of the statement and the '.' or '->' of the
/// call; once the postfix-expression that starts the statement has reached
/// the call, its parsed receiver and the mark of its start.
struct TokenInjectionParser::StatementCall {
  SourceLocation Start;
  SourceLocation Dot;
  bool Stopped = false;
  ExprResult Object;
  Preprocessor::CurrentTokenMark Mark;
};

void TokenInjectionParser::MacroCallParser::parseFromName() {
  if (P.Tok.is(tok::annot_cxxscope)) {
    P.Actions.RestoreNestedNameSpecifierAnnotation(
        P.Tok.getAnnotationValue(), P.Tok.getAnnotationRange(), SS);
    P.ConsumeAnnotationToken();
  }
  Name = P.Tok.getIdentifierInfo();
  NameLoc = P.ConsumeToken();
  P.ConsumeToken(); // '!'

  // The arguments: every token up to the matching closing bracket; (), []
  // and {} must balance, whatever bracket opened the argument.
  SourceLocation OpenLoc = P.Tok.getLocation();
  SmallVector<tok::TokenKind, 16> Closers{closerOf(P.Tok.getKind())};
  P.ConsumeAnyToken();
  while (true) {
    if (P.Tok.is(tok::eof)) {
      P.Diag(OpenLoc, diag::err_ti_macro_unterminated);
      Unterminated = true;
      break;
    }
    tok::TokenKind K = P.Tok.getKind();
    if (tok::TokenKind C = closerOf(K); C != tok::unknown) {
      Closers.push_back(C);
    } else if (K == tok::r_paren || K == tok::r_square || K == tok::r_brace) {
      if (K != Closers.back()) {
        if (Balanced)
          P.Diag(P.Tok, diag::err_ti_macro_mismatched_bracket)
              << tok::getPunctuatorSpelling(K);
        Balanced = false;
        // A bracket that closes an outer one ends the inner ones; any other
        // is skipped.
        if (llvm::is_contained(Closers, K)) {
          while (Closers.back() != K)
            Closers.pop_back();
        }
      }
      if (Closers.back() == K) {
        Closers.pop_back();
        if (Closers.empty())
          break;
      }
    }
    Args.push_back(P.Tok);
    P.ConsumeAnyToken();
  }
  // The current token is the closing bracket, or the end of the file.
  CallRange = SourceRange(NameLoc, Unterminated ? P.PrevTokLocation
                                                : P.Tok.getLocation());
}

const TokenSequence *TokenInjectionParser::MacroCallParser::evaluate(
    const SemaTokenInjection::MacroReceiver *Receiver) {
  // An invalid qualifier has been diagnosed.
  if (!Balanced || Unterminated || SS.isInvalid())
    return nullptr;
  if (macroCallDepth(P.PP.getSourceManager(), NameLoc) >= MaxMacroCallDepth) {
    P.Diag(NameLoc, diag::err_ti_macro_depth) << MaxMacroCallDepth << Name;
    return nullptr;
  }
  return P.Actions.TokenInjection().ActOnMacroCall(
      P.getCurScope(), SS, Name, NameLoc, Receiver, Args, CallRange);
}

bool TokenInjectionParser::MacroCallParser::parseReceiverCall(
    SourceLocation Start, ExprResult Object, const TokenSequence *&Seq) {
  Seq = nullptr;
  bool IsArrow = P.Tok.is(tok::arrow);
  SmallVector<Token, 16> ReceiverTokens;
  bool HaveTokens =
      TIP.getReceiverTokens(Start, P.Tok.getLocation(), ReceiverTokens);
  P.ConsumeToken(); // '.' or '->'
  // GCC skips 'template' (obj.template name!(...) is obj.name!(...)).
  if (P.Tok.is(tok::kw_template))
    P.ConsumeToken();
  // A qualifier is looked up as written, not in the class of the object.
  if (P.Tok.isNot(tok::identifier) || P.NextToken().is(tok::coloncolon)) {
    if (P.Tok.isNot(tok::annot_cxxscope))
      P.TryAnnotateCXXScopeToken();
    // An erroneous qualifier that was not annotated: skip it.
    while (P.Tok.isOneOf(tok::coloncolon, tok::annot_cxxscope,
                         tok::identifier) &&
           !(P.Tok.is(tok::identifier) && P.NextToken().is(tok::exclaim)) &&
           !(P.Tok.is(tok::annot_cxxscope) &&
             P.NextToken().is(tok::identifier) &&
             P.GetLookAheadToken(2).is(tok::exclaim))) {
      SS.SetInvalid(P.Tok.getLocation());
      P.ConsumeAnyToken();
    }
  }
  parseFromName();
  if (!Object.isUsable()) {
    // The receiver has been diagnosed; the call is consumed unevaluated.
    if (!Unterminated)
      P.ConsumeAnyToken();
    return false;
  }
  if (!HaveTokens) {
    P.Diag(NameLoc, diag::err_ti_macro_receiver_unavailable) << Name;
    return true;
  }
  SemaTokenInjection::MacroReceiver Receiver;
  Receiver.Tokens = ReceiverTokens;
  Receiver.IsArrow = IsArrow;
  if (!Object.get()->isTypeDependent())
    Receiver.Object = Object.get();
  Seq = evaluate(&Receiver);
  return true;
}

void TokenInjectionParser::MacroCallParser::splice(
    Preprocessor::CurrentTokenMark Begin, MacroCallSite Site,
    const TokenSequence *Seq) {
  bool StartsUnit = Site == MacroCallSite::Statement ||
                    Site == MacroCallSite::Declaration ||
                    Site == MacroCallSite::MemberDeclaration;
  SmallVector<Token, 32> Expansion;
  if (Seq) {
    Expansion.assign(Seq->tokens().begin(), Seq->tokens().end());
    P.PP.relocateInjectedTokens(Expansion, CallRange,
                                SrcMgr::ExpansionKind::MacroCall);
    TIP.prepareInjectedTokens(Expansion);
    // A ';' after the call at the start of a statement or declaration goes
    // with it if the expansion ends with ';' (GCC M4 decision 8).
    if (StartsUnit && !Expansion.empty() && Expansion.back().is(tok::semi) &&
        P.NextToken().is(tok::semi))
      P.ConsumeAnyToken();
    // The stream goes on after the last replaced token (receiver tokens).
    if (TIP.ReceiverSitesActive && !TIP.InjectedLog.empty())
      TIP.InjectedLog.back().ReplacedEnd = P.Tok.getLocation();
  } else if (Site != MacroCallSite::Declaration &&
             Site != MacroCallSite::MemberDeclaration) {
    // Where an expression can stand, an erroneous call is an invalid one, so
    // that the error does not cascade.
    Token Placeholder;
    Placeholder.startToken();
    Placeholder.setKind(tok::annot_primary_expr);
    Placeholder.setLocation(NameLoc);
    Placeholder.setAnnotationEndLoc(CallRange.getEnd());
    Parser::setExprAnnotation(Placeholder, ExprError());
    Expansion.push_back(Placeholder);
  }
  // The end of the file is not part of the call: it follows the expansion.
  if (Unterminated)
    Expansion.push_back(P.Tok);
  TIP.spliceTokens(Begin, Expansion);
}

bool TokenInjectionParser::spliceRawMacroCall(MacroCallSite Site) {
  // The shape [::] (identifier ::)* identifier ! bracket, the qualifier
  // possibly annotated already. The common case costs one lookahead.
  if (P.Tok.is(tok::identifier) &&
      !P.NextToken().isOneOf(tok::exclaim, tok::coloncolon))
    return false;
  unsigned NameIdx;
  if (!macroCallName(P, 0, &NameIdx))
    return false;

  // The qualifier, by the parser's own nested-name-specifier.
  if (NameIdx != 0) {
    if (P.Tok.isNot(tok::annot_cxxscope) &&
        (P.TryAnnotateCXXScopeToken() || P.Tok.isNot(tok::annot_cxxscope)))
      return false;
    if (P.NextToken().isNot(tok::identifier) ||
        P.GetLookAheadToken(2).isNot(tok::exclaim))
      return false;
  }
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  MacroCallParser Call(*this);
  Call.parseFromName();
  Call.splice(Begin, Site, Call.evaluate(/*Receiver=*/nullptr));
  return true;
}

//===----------------------------------------------------------------------===//
// Receiver calls obj.name!(...) (T2-RECV)
//===----------------------------------------------------------------------===//
//
// GCC (current tests, superseding IMPLEMENTATION_NOTES 100024/27/28): the
// receiver is the tokens as written of the postfix-expression left of the
// '.' or '->', within the layer of its first token: the source, or the
// expansion that token comes from; a receiver that starts inside an
// expansion is the rest of that expansion and then the tokens after the
// call that produced it. The expansion replaces the whole postfix-expression
// (receiver included), which is then parsed again from its start.

void TokenInjectionParser::logInjectedTokens(ArrayRef<Token> Toks) {
  if (!ReceiverSitesActive)
    return;
  unsigned Entry = InjectedLog.size();
  InjectedLog.push_back({SmallVector<Token, 0>(Toks.begin(), Toks.end()), {}});
  for (unsigned I = 0, N = Toks.size(); I != N; ++I)
    if (Toks[I].getLocation().isValid())
      InjectedTokenIndex[Toks[I].getLocation().getRawEncoding()] = {Entry, I};
}

bool TokenInjectionParser::getReceiverTokens(
    SourceLocation Start, SourceLocation Op,
    SmallVectorImpl<Token> &Out) const {
  const TokenRecorder *Rec = P.Actions.TokenInjection().getTokenRecorder();
  constexpr unsigned Source = ~0u;
  // The layer of a token and its index there. A token of an expansion that
  // kept its location (an argument of the call) is in the expansion: the
  // parser reads the copy, not the argument it consumed.
  auto Locate = [&](SourceLocation L, unsigned &Entry, size_t &Index) {
    auto It = InjectedTokenIndex.find(L.getRawEncoding());
    if (It != InjectedTokenIndex.end()) {
      Entry = It->second.first;
      Index = It->second.second;
      return true;
    }
    if (!Rec)
      return false;
    std::optional<unsigned> I = Rec->find(L);
    if (!I)
      return false;
    Entry = Source;
    Index = *I;
    return true;
  };
  unsigned Entry;
  size_t Index;
  if (!Locate(Start, Entry, Index))
    return false;
  // Each step leaves an expansion for the layer it was spliced into.
  for (unsigned Steps = 0, MaxSteps = InjectedLog.size() + 1;
       Steps != MaxSteps; ++Steps) {
    ArrayRef<Token> Layer = Entry == Source
                                ? Rec->tokens()
                                : ArrayRef<Token>(InjectedLog[Entry].Tokens);
    for (; Index < Layer.size(); ++Index) {
      if (Layer[Index].getLocation() == Op)
        return true;
      Out.push_back(Layer[Index]);
    }
    if (Entry == Source)
      return false;
    SourceLocation End = InjectedLog[Entry].ReplacedEnd;
    if (End.isInvalid() || !Locate(End, Entry, Index))
      return false;
    ++Index;
  }
  return false;
}

bool TokenInjectionParser::spliceReceiverCall(ExprResult &LHS) {
  // '.' or '->', template_opt, a macro call name.
  unsigned I = P.GetLookAheadToken(1).is(tok::kw_template) ? 2 : 1;
  if (!macroCallName(P, I))
    return false;
  // The postfix-expression must have started where it is registered; a
  // suffix loop of something else (an Objective-C message, the recovery of
  // a constraint expression) does not splice.
  PostfixStartScope *Scope = InnermostPostfixStart;
  if (!Scope ||
      (LHS.isUsable() && LHS.get()->getBeginLoc() != Scope->Start))
    return false;

  // The call that onExpressionStatement() has chosen: stop here.
  if (StatementCall *SC = InnermostStatementCall;
      SC && SC->Dot == P.Tok.getLocation() && SC->Start == Scope->Start) {
    SC->Stopped = true;
    SC->Object = LHS;
    SC->Mark = Scope->Mark;
    return true;
  }

  MacroCallParser Call(*this);
  const TokenSequence *Seq;
  if (!Call.parseReceiverCall(Scope->Start, LHS, Seq)) {
    LHS = ExprError();
    return true;
  }
  Call.splice(Scope->Mark, MacroCallSite::CastExpression, Seq);
  LHS = Scope->Restart();
  return true;
}

bool TokenInjectionParser::MacroCallParser::findStatementCall(
    TokenInjectionParser &TIP, StatementCall &SC) {
  Parser &P = TIP.P;
  // The first '.' or '->' outside brackets, before the ';' or a closing
  // bracket that ends the statement, followed by a macro call name. Braces
  // are brackets too (GCC stops at a '{': S{4}.decl!(k); is not a statement
  // macro there, KNOWN_ISSUES 62).
  unsigned Depth = 0;
  for (unsigned I = 0;; ++I) {
    const Token &T = peekToken(P, I);
    switch (T.getKind()) {
    case tok::eof:
      return false;
    case tok::semi:
      if (Depth == 0)
        return false;
      break;
    case tok::l_paren:
    case tok::l_square:
    case tok::l_brace:
      ++Depth;
      break;
    case tok::r_paren:
    case tok::r_square:
    case tok::r_brace:
      if (Depth == 0)
        return false;
      --Depth;
      break;
    case tok::period:
    case tok::arrow:
      if (Depth == 0 && macroCallName(P, I + 1)) {
        SC.Start = P.Tok.getLocation();
        SC.Dot = T.getLocation();
        return true;
      }
      break;
    default:
      break;
    }
  }
}

ExprResult TokenInjectionParser::MacroCallParser::parseUpToStatementCall(
    TokenInjectionParser &TIP, StatementCall &SC) {
  StatementCall *Prev = TIP.InnermostStatementCall;
  TIP.InnermostStatementCall = &SC;
  ExprResult E = TIP.P.ParseExpression();
  TIP.InnermostStatementCall = Prev;
  if (SC.Stopped && TIP.P.Tok.getLocation() != SC.Dot)
    SC.Stopped = false;
  return E;
}

TokenInjectionParser::ExprStmtHookResult
TokenInjectionParser::onExpressionStatement(Parser::ParsedStmtContext StmtCtx,
                                            StmtResult &Result,
                                            ExprResult &Expr) {
  if (!ReceiverSitesActive)
    return ExprStmtHookResult::None;
  StatementCall SC;
  if (!MacroCallParser::findStatementCall(*this, SC))
    return ExprStmtHookResult::None;
  Expr = MacroCallParser::parseUpToStatementCall(*this, SC);
  if (!SC.Stopped)
    return ExprStmtHookResult::Expression;

  // A statement macro: its expansion replaces the statement from its first
  // token, and the statement is parsed again.
  MacroCallParser Call(*this);
  const TokenSequence *Seq;
  if (!Call.parseReceiverCall(SC.Start, SC.Object, Seq)) {
    Expr = ExprError();
    return ExprStmtHookResult::Expression;
  }
  Call.splice(SC.Mark, MacroCallSite::Statement, Seq);
  if (P.Tok.isOneOf(tok::r_brace, tok::eof)) {
    // Nothing is left of the statement.
    Result = P.Actions.ActOnNullStmt(P.PrevTokLocation);
    return ExprStmtHookResult::Restarted;
  }
  SourceLocation Loc = P.Tok.getLocation();
  Parser::StmtVector Stmts;
  Result = P.ParseStatementOrDeclaration(Stmts, StmtCtx);
  // A consteval block whose queue was drained as statements into Stmts.
  if (!Stmts.empty()) {
    if (Result.isUsable())
      Stmts.push_back(Result.get());
    Result = P.Actions.ActOnCompoundStmt(Loc, P.PrevTokLocation, Stmts,
                                         /*isStmtExpr=*/false);
  }
  return ExprStmtHookResult::Restarted;
}

bool TokenInjectionParser::MacroCallParser::spliceLeadingReceiverCall(
    TokenInjectionParser &TIP, MacroCallSite Site) {
  Parser &P = TIP.P;
  StatementCall SC;
  switch (Site) {
  case MacroCallSite::Declaration:
  case MacroCallSite::MemberDeclaration:
    // GCC kind 1 (Clang also at class scope, which GCC lacks: KNOWN_ISSUES
    // 65): a receiver call at the start of what is not a declaration.
    if (!findStatementCall(TIP, SC) || P.isDeclarationStatement())
      return false;
    break;
  case MacroCallSite::DeclSpecifier:
    // GCC kind -3: a type-specifier-seq starting with name.m!(...) or
    // name->m!(...), which no type can start with.
    if (P.Tok.isNot(tok::identifier) ||
        !P.NextToken().isOneOf(tok::period, tok::arrow) ||
        !P.GetLookAheadToken(2).is(tok::identifier) ||
        !P.GetLookAheadToken(3).is(tok::exclaim) ||
        closerOf(P.GetLookAheadToken(4).getKind()) == tok::unknown)
      return false;
    SC.Start = P.Tok.getLocation();
    SC.Dot = P.NextToken().getLocation();
    break;
  default:
    return false;
  }
  SourceLocation StartLoc = SC.Start;
  parseUpToStatementCall(TIP, SC);
  if (!SC.Stopped) {
    // An expression where a declaration was expected; it has been parsed.
    if (Site != MacroCallSite::DeclSpecifier) {
      P.Diag(StartLoc, diag::err_expected_external_declaration);
      P.SkipUntil(tok::semi);
    }
    return true;
  }
  MacroCallParser Call(TIP);
  const TokenSequence *Seq;
  if (!Call.parseReceiverCall(SC.Start, SC.Object, Seq))
    return true;
  Call.splice(SC.Mark, Site, Seq);
  return true;
}

// The test hook and the stress mode splice the same tokens at every site; the
// real calls (T2-CALL, T2-RECV) depend on Site.
bool TokenInjectionParser::spliceMacroCall(MacroCallSite Site) {
  const LangOptions &LangOpts = P.getLangOpts();
  if (LangOpts.TokenInjectionTestHooks && P.Tok.is(tok::identifier) &&
      P.Tok.getIdentifierInfo()->isStr("__ti_test_splice") &&
      P.NextToken().is(tok::exclaim) && P.GetLookAheadToken(2).is(tok::l_paren))
    return spliceTestMacroCall();
  if (LangOpts.ProcMacro &&
      (spliceRawMacroCall(Site) ||
       (ReceiverSitesActive &&
        MacroCallParser::spliceLeadingReceiverCall(*this, Site))))
    return true;
  if (LangOpts.TokenSpliceStress)
    return spliceStressRun();
  return false;
}
