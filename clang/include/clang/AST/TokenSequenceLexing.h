//===--- TokenSequenceLexing.h - Tokens a sequence cannot hold --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// The tokens of a token sequence are tokens of C++ after preprocessing.
/// Where the tokens of a sequence are lexed (the body of a token sequence
/// literal ^^{ ... }, the text of std::meta::tokenize), a preprocessing token
/// that is no such token is an error, reported there and dropped, as the GCC
/// implementation does ("stray '#' in program"): '#' and '##' (also '%:',
/// '%:%:', '#@'), a character that begins no token ('@', '`', '\' outside an
/// interpolator), and an unterminated character or string literal.
///
/// A separate header so that its users (the literal parser, tokenize) do not
/// make TokenSequence.h, which the AST visitors include, change.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_TOKENSEQUENCELEXING_H
#define LLVM_CLANG_AST_TOKENSEQUENCELEXING_H

#include "clang/Basic/LLVM.h"
#include "clang/Lex/Token.h"
#include <optional>
#include <string>

namespace clang {

class SourceManager;

/// A preprocessing token that is not a token of C++, as the diagnostics name
/// it: err_ti_stray_token << Unterminated << Text.
struct StrayToken {
  /// An unterminated character or string literal ("missing terminating '
  /// character"); otherwise a stray token ("stray '#' in program").
  bool Unterminated = false;
  /// The token as written ('%:'), the character that begins no token ('@';
  /// '\1' for a control character), or the quote of the literal.
  std::string Text;
};

/// The stray token \p Tok is, or nullopt if it is a token of C++. \p SM
/// gives the text of characters that begin no token.
std::optional<StrayToken> getStrayToken(const Token &Tok,
                                        const SourceManager &SM);

} // namespace clang

#endif // LLVM_CLANG_AST_TOKENSEQUENCELEXING_H
