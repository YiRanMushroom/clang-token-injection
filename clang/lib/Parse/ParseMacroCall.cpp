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

#include "clang/Basic/DiagnosticParse.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Parse/TokenInjectionParser.h"

using namespace clang;

// The test hook and the stress mode splice the same tokens at every site; the
// real calls (T2-CALL) depend on Site.
bool TokenInjectionParser::spliceMacroCall(MacroCallSite Site) {
  const LangOptions &LangOpts = P.getLangOpts();
  if (LangOpts.TokenInjectionTestHooks && P.Tok.is(tok::identifier) &&
      P.Tok.getIdentifierInfo()->isStr("__ti_test_splice") &&
      P.NextToken().is(tok::exclaim) &&
      P.GetLookAheadToken(2).is(tok::l_paren))
    return spliceTestMacroCall();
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
