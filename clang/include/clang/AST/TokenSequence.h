//===--- TokenSequence.h - Token sequence values ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// TokenSequence, the value behind a std::meta::token_sequence (token
/// injection, clang/docs/TokenInjection.rst): an immutable sequence of
/// clang::Token whose tokens are always one contiguous array.
///
/// A sequence is a view of a prefix of a buffer that is only ever appended
/// to. Appending to a sequence that views the whole used part of its buffer
/// writes past it, when there is room, and gives a view of the longer prefix;
/// every other view still sees exactly what it saw. Otherwise both operands
/// are copied into a new buffer with spare capacity. So building a sequence
/// with += in a loop is amortized linear, and a copy of a sequence never
/// copies tokens. (Prepending in a loop copies every time.) The design is
/// adapted from brevzin/llvm-project (see TokenSequence::concat).
///
/// Nodes and buffers are allocated in the ASTContext and live until the end
/// of the translation unit; they are never freed or reference counted, so an
/// APValue can hold a plain pointer to a node.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_TOKENSEQUENCE_H
#define LLVM_CLANG_AST_TOKENSEQUENCE_H

#include "clang/Basic/LLVM.h"
#include "clang/Lex/Token.h"
#include "llvm/ADT/ArrayRef.h"

namespace llvm {
class FoldingSetNodeID;
class raw_ostream;
} // namespace llvm

namespace clang {

class ASTContext;

class TokenSequence {
public:
  /// The empty sequence (one per ASTContext is not needed: any empty node
  /// is equal to any other).
  static const TokenSequence *createEmpty(const ASTContext &C);

  /// A sequence holding a copy of \p Toks.
  static const TokenSequence *create(const ASTContext &C,
                                     ArrayRef<Token> Toks);

  /// The tokens of \p LHS followed by those of \p RHS. Amortized O(size of
  /// RHS) when LHS is the latest sequence built on its buffer; returns one
  /// of the operands when the other is empty.
  static const TokenSequence *concat(const ASTContext &C,
                                     const TokenSequence *LHS,
                                     const TokenSequence *RHS);

  unsigned size() const { return Size; }
  bool empty() const { return Size == 0; }

  /// The tokens, contiguous.
  ArrayRef<Token> tokens() const {
    return Buf ? ArrayRef<Token>(Buf->Data, Size) : ArrayRef<Token>();
  }

  /// Equality of token sequences: the same number of tokens and, in order,
  /// the same kind and value (identifier, literal spelling, annotation
  /// value). Source locations and whitespace are ignored, as in the GCC
  /// implementation. Equal sequences need not share a node.
  bool isIdentical(const TokenSequence &Other) const;

  /// Hashes what isIdentical compares.
  void Profile(llvm::FoldingSetNodeID &ID) const;

  /// Prints the spellings, with a space where the source had one and where
  /// two tokens would otherwise lex as one. Annotation tokens (bound
  /// elements) print as their annotation kind in angle brackets.
  void print(raw_ostream &OS) const;

  /// The spelling of \p Tok without a SourceManager: identifiers and keywords
  /// by their IdentifierInfo, literals by their literal data, punctuators by
  /// their kind (a digraph prints as its primary spelling); empty for an
  /// annotation token.
  static StringRef spelling(const Token &Tok);

private:
  /// Storage shared by the sequences built on it; Used tokens are written,
  /// Capacity fit.
  struct Buffer {
    Token *Data;
    unsigned Used;
    unsigned Capacity;
  };

  TokenSequence(Buffer *Buf, unsigned Size) : Buf(Buf), Size(Size) {}

  /// A new buffer holding \p A then \p B, with room for \p Capacity tokens.
  static Buffer *makeBuffer(const ASTContext &C, ArrayRef<Token> A,
                            ArrayRef<Token> B, unsigned Capacity);

  Buffer *Buf;
  unsigned Size;
};

} // namespace clang

#endif // LLVM_CLANG_AST_TOKENSEQUENCE_H
