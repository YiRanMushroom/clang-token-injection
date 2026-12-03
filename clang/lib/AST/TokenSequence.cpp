//===--- TokenSequence.cpp - Token sequence values ------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/AST/TokenSequence.h"
#include "clang/AST/ASTContext.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/IdentifierTable.h"
#include "clang/Basic/TokenKinds.h"
#include "llvm/ADT/FoldingSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>

using namespace clang;

TokenSequence::Buffer *TokenSequence::makeBuffer(const ASTContext &C,
                                                ArrayRef<Token> A,
                                                ArrayRef<Token> B,
                                                unsigned Capacity) {
  assert(A.size() + B.size() <= Capacity && "buffer too small");
  Token *Data = new (C) Token[Capacity];
  std::copy(B.begin(), B.end(), std::copy(A.begin(), A.end(), Data));
  return new (C) Buffer{Data, unsigned(A.size() + B.size()), Capacity};
}

const TokenSequence *TokenSequence::createEmpty(const ASTContext &C) {
  return new (C) TokenSequence(nullptr, 0);
}

const TokenSequence *TokenSequence::create(const ASTContext &C,
                                           ArrayRef<Token> Toks) {
  if (Toks.empty())
    return createEmpty(C);
  return new (C)
      TokenSequence(makeBuffer(C, Toks, {}, Toks.size()), Toks.size());
}

// The append-in-place buffer with prefix views is adapted (design only; the
// code is written anew, the buffer state is kept per buffer instead of in a
// global map) from AppendTokenSequenceData in brevzin/llvm-project, branch
// compiler-explorer/barry, commit 954c3daea842,
// clang/lib/AST/Reflection.cpp:64-100.
const TokenSequence *TokenSequence::concat(const ASTContext &C,
                                           const TokenSequence *LHS,
                                           const TokenSequence *RHS) {
  if (RHS->empty())
    return LHS;
  if (LHS->empty())
    return RHS;
  unsigned N = LHS->Size + RHS->Size;
  Buffer *B = LHS->Buf;
  if (B->Used == LHS->Size && N <= B->Capacity) {
    // RHS may view this same buffer (ts += ts); it lies within the used
    // prefix, so it does not overlap what is written.
    ArrayRef<Token> R = RHS->tokens();
    std::copy(R.begin(), R.end(), B->Data + B->Used);
    B->Used = N;
    return new (C) TokenSequence(B, N);
  }
  return new (C) TokenSequence(
      makeBuffer(C, LHS->tokens(), RHS->tokens(), std::max(2 * N, 16u)), N);
}

StringRef TokenSequence::spelling(const Token &Tok) {
  if (Tok.isAnnotation())
    return {};
  if (const IdentifierInfo *II = Tok.getIdentifierInfo())
    return II->getName();
  if (Tok.is(tok::raw_identifier))
    return Tok.getRawIdentifier();
  if (Tok.isLiteral() && Tok.getLiteralData())
    return StringRef(Tok.getLiteralData(), Tok.getLength());
  if (const char *P = tok::getPunctuatorSpelling(Tok.getKind()))
    return P;
  if (const char *K = tok::getKeywordSpelling(Tok.getKind()))
    return K;
  return {};
}

static bool tokensEqual(const Token &A, const Token &B) {
  if (A.getKind() != B.getKind())
    return false;
  if (A.isAnnotation())
    return A.getAnnotationValue() == B.getAnnotationValue();
  return TokenSequence::spelling(A) == TokenSequence::spelling(B);
}

bool TokenSequence::isIdentical(const TokenSequence &Other) const {
  if (this == &Other)
    return true;
  if (Size != Other.Size)
    return false;
  ArrayRef<Token> A = tokens(), B = Other.tokens();
  for (unsigned I = 0; I != Size; ++I)
    if (!tokensEqual(A[I], B[I]))
      return false;
  return true;
}

void TokenSequence::Profile(llvm::FoldingSetNodeID &ID) const {
  ID.AddInteger(Size);
  for (const Token &T : tokens()) {
    ID.AddInteger(T.getKind());
    if (T.isAnnotation())
      ID.AddPointer(T.getAnnotationValue());
    else
      ID.AddString(spelling(T));
  }
}

/// Whether the spelling of \p Prev followed directly by that of \p Cur could
/// lex differently from the two tokens.
static bool needsSpace(const Token &Prev, const Token &Cur) {
  if (Cur.hasLeadingSpace())
    return true;
  if (Prev.isAnnotation() || Cur.isAnnotation())
    return true;
  StringRef P = TokenSequence::spelling(Prev);
  StringRef C = TokenSequence::spelling(Cur);
  if (P.empty() || C.empty())
    return false;
  auto IsWordChar = [](char Ch) {
    return isAlphanumeric(Ch) || Ch == '_' || Ch == '$' ||
           static_cast<unsigned char>(Ch) >= 0x80;
  };
  // Identifiers, keywords and numbers merge; so do a word and a literal
  // (a prefix or suffix such as u8"x" or 1_km).
  if (IsWordChar(P.back()) && (IsWordChar(C.front()) || C.front() == '"' ||
                               C.front() == '\''))
    return true;
  if ((P.back() == '"' || P.back() == '\'') && IsWordChar(C.front()))
    return true;
  // A number followed by '.' or a sign could extend it (1. or 1e+).
  if (Prev.is(tok::numeric_constant) &&
      (C.front() == '.' || C.front() == '+' || C.front() == '-'))
    return true;
  // Two punctuators: whether the first one plus the next character starts
  // a longer punctuator (+ +, - >, < <, : :, . . ., / *, ...).
  if (tok::getPunctuatorSpelling(Prev.getKind()) &&
      tok::getPunctuatorSpelling(Cur.getKind())) {
    std::string Joined = (P + C.substr(0, 1)).str();
    for (unsigned K = 0; K != tok::NUM_TOKENS; ++K)
      if (const char *S = tok::getPunctuatorSpelling(tok::TokenKind(K)))
        if (StringRef(S).starts_with(Joined))
          return true;
    // Comments: '/' followed by '/' or '*'.
    if (P.back() == '/' && (C.front() == '/' || C.front() == '*'))
      return true;
  }
  return false;
}

void TokenSequence::print(raw_ostream &OS) const {
  const Token *Prev = nullptr;
  for (const Token &T : tokens()) {
    if (Prev && needsSpace(*Prev, T))
      OS << ' ';
    if (T.isAnnotation())
      OS << '<' << tok::getTokenName(T.getKind()) << '>';
    else
      OS << spelling(T);
    Prev = &T;
  }
}
