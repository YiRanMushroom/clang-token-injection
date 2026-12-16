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
#include "llvm/ADT/STLFunctionalExtras.h"
#include <optional>
#include <string>

namespace clang {

class ASTContext;
class SourceManager;
class TokenRecorder;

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

/// Lexes \p Text into tokens of a sequence, without preprocessing (as
/// std::meta::tokenize does): in a buffer of its own named
/// \p BufferName, included at \p IncludeLoc, so that the tokens have
/// locations and keep their literal data. Identifiers are looked up
/// (keywords get their kind); a token keeps the leading space written before
/// it, the first one too. A stray
/// token is passed to \p OnStray and dropped; lexing stops, returning false,
/// if \p OnStray returns false.
bool lexTokenText(ASTContext &C, StringRef Text, StringRef BufferName,
                  SourceLocation IncludeLoc, SmallVectorImpl<Token> &Out,
                  llvm::function_ref<bool(const StrayToken &)> OnStray);

/// Where the text of tokenize comes from (std::meta::text_origin, spec 1.3):
/// it starts at File:Line:Column, 1-based.
struct TextOrigin {
  std::string File;
  unsigned Line = 1;
  unsigned Column = 1;
};

/// lexTokenText, with the text at \p Origin: the buffer presumes it is that
/// file from that line on (a line note, as #line makes) and starts with
/// Column - 1 spaces, so that the tokens' presumed locations are where the
/// text says it comes from. The first token's leading space is that of the
/// text. The buffer is a text origin buffer (clang/Basic/TextOrigin.h).
bool lexTokenTextAt(ASTContext &C, StringRef Text, const TextOrigin &Origin,
                    SourceLocation IncludeLoc, SmallVectorImpl<Token> &Out,
                    llvm::function_ref<bool(const StrayToken &)> OnStray);

/// A location at \p Origin, for a token of tokenize that has no text of its
/// own there (a reflection piece).
SourceLocation makeTextOriginLoc(ASTContext &C, const TextOrigin &Origin,
                                 SourceLocation IncludeLoc);

/// The position after \p Text, which starts at \p Origin: a newline goes
/// on at the next line, column 1; any other byte one column on.
TextOrigin advanceTextOrigin(TextOrigin Origin, StringRef Text);

/// The text of \p Toks (std::meta::source_text_of) if they are one piece of source text, as the
/// GCC implementation defines it; no bound token (nothing interpolated) is.
/// An empty sequence is "".
/// - Written text: all of them written in one source file (not the buffer of
///   tokenize), in order, and the text from the first
///   to the last lexes (without preprocessing) to exactly these tokens at
///   these places. The result is that text, whitespace and comments kept.
/// - Otherwise (a token from a preprocessor macro expansion, a directive or
///   an empty macro in between): a run of consecutive tokens of the
///   translation unit after preprocessing, as \p TU recorded them. The result
///   is the text of the tokens, spaced as display_string_of. Not without
///   \p TU.
std::optional<std::string> getSourceText(const ASTContext &C,
                                         ArrayRef<Token> Toks,
                                         const TokenRecorder *TU);

} // namespace clang

#endif // LLVM_CLANG_AST_TOKENSEQUENCELEXING_H
