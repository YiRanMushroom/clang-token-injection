//===- TokenSequenceLiteralTracker.h - Tokens of a literal, or code? -*- C++
//-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Token injection: the tokens between the
// braces of a token sequence literal ^^{ ... } are data: nothing in them is
// parsed or looked up where the literal is written. The operand of an
// interpolation \( ... ) that the literal being read fills in is code again.
// This follows a run of tokens and tells which of the two the next token is,
// for readers that see the tokens before a parser does (the lexer, a
// lookahead, tokens about to be spliced).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LEX_TOKENSEQUENCELITERALTRACKER_H
#define LLVM_CLANG_LEX_TOKENSEQUENCELITERALTRACKER_H

#include "clang/Basic/TokenKinds.h"
#include "llvm/ADT/SmallVector.h"

namespace clang {

class TokenSequenceLiteralTracker {
  struct Frame {
    /// The operand of an interpolation (code), not a literal (tokens).
    bool Operand;
    /// A literal: the braces open inside it. An operand: the parentheses open
    /// in it, its own included.
    unsigned Open;
    /// A literal: for each literal nested in it that is still open, Open at
    /// its brace. An interpolation with as many carets as there are nested
    /// literals around it belongs to this literal: its operand is read now.
    llvm::SmallVector<unsigned, 2> Nested;
  };
  llvm::SmallVector<Frame, 2> Frames;
  bool AfterCaretCaret = false;
  /// In a literal, after a backslash: the carets read since.
  bool AfterBackslash = false;
  unsigned Carets = 0;

public:
  /// Whether no literal is open.
  bool empty() const { return Frames.empty(); }

  /// Whether the next token is a token of a literal rather than code.
  bool inLiteralTokens() const {
    return !Frames.empty() && !Frames.back().Operand;
  }

  /// The next token of the run: its kind, and whether it is a backslash
  /// (asked only while inLiteralTokens()).
  void note(tok::TokenKind K, bool IsBackslash) {
    // Code outside literals, where no literal starts.
    if (Frames.empty() && K != tok::l_brace) {
      AfterCaretCaret = K == tok::caretcaret;
      return;
    }
    noteInLiteral(K, IsBackslash);
  }

private:
  void noteInLiteral(tok::TokenKind K, bool IsBackslash) {
    bool WasCaretCaret = AfterCaretCaret;
    AfterCaretCaret = K == tok::caretcaret;
    if (Frames.empty() || Frames.back().Operand) {
      if (K == tok::l_brace && WasCaretCaret)
        Frames.push_back({/*Operand=*/false, 0, {}});
      else if (Frames.empty())
        ;
      else if (K == tok::l_paren)
        ++Frames.back().Open;
      else if (K == tok::r_paren && --Frames.back().Open == 0)
        Frames.pop_back();
      return;
    }
    Frame &F = Frames.back();
    if (AfterBackslash) {
      if (K == tok::caret || K == tok::caretcaret) {
        Carets += K == tok::caret ? 1 : 2;
        return;
      }
      AfterBackslash = false;
      if (K == tok::l_paren && Carets == F.Nested.size()) {
        Frames.push_back({/*Operand=*/true, 1, {}});
        return;
      }
    }
    if (IsBackslash) {
      AfterBackslash = true;
      Carets = 0;
    } else if (K == tok::l_brace) {
      if (WasCaretCaret)
        F.Nested.push_back(F.Open);
      ++F.Open;
    } else if (K == tok::r_brace) {
      if (F.Open == 0) {
        Frames.pop_back();
        return;
      }
      --F.Open;
      if (!F.Nested.empty() && F.Nested.back() == F.Open)
        F.Nested.pop_back();
    }
  }
};

} // namespace clang

#endif // LLVM_CLANG_LEX_TOKENSEQUENCELITERALTRACKER_H
