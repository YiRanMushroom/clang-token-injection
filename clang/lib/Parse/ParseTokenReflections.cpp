//===--- ParseTokenReflections.cpp - Token reflections: parser part -------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The parser part of token reflections (-ftoken-reflections): the token
// ranges of the parts of declarations that the parser caches and parses
// later, recorded in the TokenRecorder when they are cached (see
// clang/AST/TokenRecorder.h).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/TokenRecorder.h"
#include "clang/Parse/TokenInjectionParser.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"

using namespace clang;

void TokenInjectionParser::onTokensOf(TokenRecorder::Part Part, Decl *D,
                                      SourceLocation First) {
  TokenRecorder *R = P.Actions.TokenInjection().getTokenRecorder();
  if (!R || !D)
    return;
  // The part ends before the current token, which follows it in the source
  // (a ',', ')', ';' or the token after a '}'): the recorder has it already,
  // and unlike the last token of the part it is never the second half of a
  // split '>>'. The tokens of the part were just cached: they are recorded
  // last, or followed only by the lookahead.
  std::optional<unsigned> Begin = R->findRecent(First);
  if (!Begin)
    return;
  std::optional<unsigned> End;
  if (P.Tok.isNot(tok::eof))
    End = R->findRecent(P.Tok.getLocation(), *Begin + 1);
  // At the end of a token stream: after the last token consumed.
  if (!End)
    if (std::optional<unsigned> Last = R->findRecent(P.PrevTokLocation, *Begin))
      End = *Last + 1;
  if (!End)
    return;
  R->setPart(Part, D, {*Begin, *End - 1});
}
