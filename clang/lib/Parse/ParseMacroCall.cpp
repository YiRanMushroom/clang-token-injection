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

// The test hook and the stress mode splice the same tokens at every site; the
// real calls (T2-CALL) depend on Site.
bool TokenInjectionParser::spliceMacroCall(MacroCallSite Site) {
  const LangOptions &LangOpts = P.getLangOpts();
  if (LangOpts.TokenInjectionTestHooks && P.Tok.is(tok::identifier) &&
      P.Tok.getIdentifierInfo()->isStr("__ti_test_splice") &&
      P.NextToken().is(tok::exclaim) && P.GetLookAheadToken(2).is(tok::l_paren))
    return spliceTestMacroCall();
  if (LangOpts.ProcMacro && spliceRawMacroCall(Site))
    return true;
  if (LangOpts.TokenSpliceStress)
    return spliceStressRun();
  return false;
}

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

bool TokenInjectionParser::spliceRawMacroCall(MacroCallSite Site) {
  // The shape [::] (identifier ::)* identifier ! bracket, the qualifier
  // possibly annotated already. The common case costs one lookahead.
  if (P.Tok.is(tok::identifier) &&
      !P.NextToken().isOneOf(tok::exclaim, tok::coloncolon))
    return false;
  auto Peek = [&](unsigned I) -> const Token & {
    return I == 0 ? P.Tok : P.GetLookAheadToken(I);
  };
  unsigned I = 0;
  if (Peek(0).isOneOf(tok::annot_cxxscope, tok::coloncolon))
    ++I;
  while (Peek(I).is(tok::identifier) && Peek(I + 1).is(tok::coloncolon))
    I += 2;
  if (!Peek(I).is(tok::identifier) || !Peek(I + 1).is(tok::exclaim) ||
      closerOf(Peek(I + 2).getKind()) == tok::unknown)
    return false;

  // The qualifier, by the parser's own nested-name-specifier.
  CXXScopeSpec SS;
  if (I != 0) {
    if (P.Tok.isNot(tok::annot_cxxscope) &&
        (P.TryAnnotateCXXScopeToken() || P.Tok.isNot(tok::annot_cxxscope)))
      return false;
    if (P.NextToken().isNot(tok::identifier) ||
        P.GetLookAheadToken(2).isNot(tok::exclaim))
      return false;
  }
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  if (P.Tok.is(tok::annot_cxxscope)) {
    P.Actions.RestoreNestedNameSpecifierAnnotation(
        P.Tok.getAnnotationValue(), P.Tok.getAnnotationRange(), SS);
    P.ConsumeAnnotationToken();
  }
  IdentifierInfo *Name = P.Tok.getIdentifierInfo();
  SourceLocation NameLoc = P.ConsumeToken();
  P.ConsumeToken(); // '!'

  // The arguments: every token up to the matching closing bracket; (), []
  // and {} must balance, whatever bracket opened the argument.
  SourceLocation OpenLoc = P.Tok.getLocation();
  SmallVector<tok::TokenKind, 16> Closers{closerOf(P.Tok.getKind())};
  P.ConsumeAnyToken();
  SmallVector<Token, 32> Args;
  bool Balanced = true;
  // An unterminated argument takes the rest of the file, as in GCC; the call
  // is then erroneous like any other.
  bool Unterminated = false;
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
  SourceRange CallRange(NameLoc, Unterminated ? P.PrevTokLocation
                                              : P.Tok.getLocation());

  const TokenSequence *Seq = nullptr;
  // An invalid qualifier has been diagnosed.
  if (Balanced && !Unterminated && !SS.isInvalid()) {
    if (macroCallDepth(P.PP.getSourceManager(), NameLoc) >= MaxMacroCallDepth)
      P.Diag(NameLoc, diag::err_ti_macro_depth) << MaxMacroCallDepth << Name;
    else
      Seq = P.Actions.TokenInjection().ActOnMacroCall(
          P.getCurScope(), SS, Name, NameLoc, /*Receiver=*/{}, Args, CallRange);
  }

  bool StartsUnit = Site == MacroCallSite::Statement ||
                    Site == MacroCallSite::Declaration ||
                    Site == MacroCallSite::MemberDeclaration;
  SmallVector<Token, 32> Expansion;
  if (Seq) {
    Expansion.assign(Seq->tokens().begin(), Seq->tokens().end());
    P.PP.relocateInjectedTokens(Expansion, CallRange,
                                SrcMgr::ExpansionKind::MacroCall);
    P.PP.dropInjectedModuleDeclarations(Expansion);
    // A ';' after the call at the start of a statement or declaration goes
    // with it if the expansion ends with ';' (GCC M4 decision 8).
    if (StartsUnit && !Expansion.empty() && Expansion.back().is(tok::semi) &&
        P.NextToken().is(tok::semi))
      P.ConsumeAnyToken();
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
  spliceTokens(Begin, Expansion);
  return true;
}
