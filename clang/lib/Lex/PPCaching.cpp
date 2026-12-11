//===--- PPCaching.cpp - Handle caching lexed tokens ----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements pieces of the Preprocessor interface that manage the
// caching of lexed tokens.
//
//===----------------------------------------------------------------------===//

#include "clang/Lex/Preprocessor.h"
using namespace clang;

Preprocessor::IsolatedTokenStreamRAII::IsolatedTokenStreamRAII(Preprocessor &PP)
    : PP(PP), SavedCachedTokens(std::move(PP.CachedTokens)),
      SavedCachedLexPos(PP.CachedLexPos),
      SavedBacktrackPositions(std::move(PP.BacktrackPositions)),
      SavedUnannotatedBacktrackTokens(std::move(PP.UnannotatedBacktrackTokens)),
      WasCaching(PP.InCachingLexMode()) {
  assert(PP.LexLevel == 0 && "cannot isolate the token stream while lexing");
  PP.ExitCachingLexMode();
  PP.CachedTokens.clear();
  PP.CachedLexPos = 0;
  PP.BacktrackPositions.clear();
  PP.UnannotatedBacktrackTokens.clear();
  LexerStackDepth = PP.IncludeMacroStack.size();
}

Preprocessor::IsolatedTokenStreamRAII::~IsolatedTokenStreamRAII() {
  assert(PP.BacktrackPositions.empty() &&
         "unbalanced backtracking in an isolated token stream");
  // Leave caching lex mode if the nested parse peeked ahead, then remove the
  // lexers it entered.
  PP.ExitCachingLexMode();
  while (PP.IncludeMacroStack.size() > LexerStackDepth)
    PP.RemoveTopOfLexerStack();
  PP.CachedTokens = std::move(SavedCachedTokens);
  PP.CachedLexPos = SavedCachedLexPos;
  PP.BacktrackPositions = std::move(SavedBacktrackPositions);
  PP.UnannotatedBacktrackTokens = std::move(SavedUnannotatedBacktrackTokens);
  if (WasCaching)
    PP.EnterCachingLexModeUnchecked();
}

std::pair<Preprocessor::CachedTokensTy::size_type, bool>
Preprocessor::LastBacktrackPos() {
  assert(isBacktrackEnabled());
  auto BacktrackPos = BacktrackPositions.back();
  bool Unannotated =
      static_cast<CachedTokensTy::difference_type>(BacktrackPos) < 0;
  return {Unannotated ? ~BacktrackPos : BacktrackPos, Unannotated};
}

// EnableBacktrackAtThisPos - From the point that this method is called, and
// until CommitBacktrackedTokens() or Backtrack() is called, the Preprocessor
// keeps track of the lexed tokens so that a subsequent Backtrack() call will
// make the Preprocessor re-lex the same tokens.
//
// Nested backtracks are allowed, meaning that EnableBacktrackAtThisPos can
// be called multiple times and CommitBacktrackedTokens/Backtrack calls will
// be combined with the EnableBacktrackAtThisPos calls in reverse order.
//
// An unannotated backtrack copies the cached tokens from the backtrack
// position on: nothing changes the cached tokens before the innermost backtrack
// position while it is active (annotations assert it, and the parser's
// tentative parses keep their current token inside the window, see
// EnableBacktrackAtCurrentToken), so Backtrack() restores the copied part only.
void Preprocessor::EnableBacktrackAtThisPos(bool Unannotated) {
  assert(LexLevel == 0 && "cannot use lookahead while lexing");
  assert(CachedLexPos <= CachedTokens.size() && "Confused caching.");
  BacktrackPositions.push_back(Unannotated ? ~CachedLexPos : CachedLexPos);
  if (Unannotated)
    UnannotatedBacktrackTokens.emplace_back(
        CachedTokensTy(CachedTokens.begin() + CachedLexPos, CachedTokens.end()),
        CachedTokens.size() - CachedLexPos);
  EnterCachingLexMode();
}

/// Whether \p A and \p B are the same token of the token stream, possibly
/// changed in place by the parser.
static bool isSameStreamToken(const Token &A, const Token &B) {
  return A.getKind() == B.getKind() && A.getLocation() == B.getLocation() &&
         A.getLastLoc() == B.getLastLoc();
}

Preprocessor::CachedTokensTy::size_type
Preprocessor::cacheCurrentToken(const Token &Current) {
  if (InCachingLexMode() && CachedLexPos != 0 &&
      isSameStreamToken(CachedTokens[CachedLexPos - 1], Current)) {
    // The usual case while caching: the current token is the last one read.
    // The parser may have changed it in place (e.g. an annotation value); the
    // cache takes what the parser holds.
    CachedTokens[CachedLexPos - 1] = Current;
    return CachedLexPos - 1;
  }
  assert(!isBacktrackEnabled() &&
         "the parser's current token is not the last cached token");
  // The current token came from below the cache. Without backtracking nothing
  // re-reads the cached tokens already read, so it can be put in front of the
  // unread ones.
  EnterCachingLexMode();
  if (CachedLexPos != 0) {
    // Read already and never read again: Current takes its place.
    CachedTokens[CachedLexPos - 1] = Current;
    return CachedLexPos - 1;
  }
  CachedTokens.insert(CachedTokens.begin() + CachedLexPos, Current);
  return CachedLexPos++;
}

void Preprocessor::enterCachedTokens(const Token *Toks, size_t N) {
  if (!isBacktrackEnabled() && CachedLexPos > N) {
    // Keep the last token read in front of Toks.
    CachedTokens[CachedLexPos - 1 - N] = CachedTokens[CachedLexPos - 1];
    std::copy(Toks, Toks + N, CachedTokens.begin() + (CachedLexPos - N));
    CachedLexPos -= N;
    return;
  }
  CachedTokens.insert(CachedTokens.begin() + CachedLexPos, Toks, Toks + N);
}

void Preprocessor::EnableBacktrackAtCurrentToken(const Token &Current,
                                                 bool Unannotated) {
  assert(LexLevel == 0 && "cannot use lookahead while lexing");
  CachedTokensTy::size_type Pos = cacheCurrentToken(Current);
  CachedLexPos = Pos;
  EnableBacktrackAtThisPos(Unannotated);
  CachedLexPos = Pos + 1;
}

Preprocessor::CurrentTokenMark
Preprocessor::markCurrentToken(const Token &Current) const {
  CurrentTokenMark Mark;
  Mark.BacktrackDepth = BacktrackPositions.size();
  Mark.Loc = Current.getLocation();
  if (isBacktrackEnabled()) {
    assert(CachedLexPos != 0 &&
           isSameStreamToken(CachedTokens[CachedLexPos - 1], Current) &&
           "the parser's current token is not the last cached token");
    Mark.CacheIndex = CachedLexPos - 1;
  }
  return Mark;
}

void Preprocessor::SpliceTokens(CurrentTokenMark Begin,
                                ArrayRef<Token> Expansion) {
  assert(LexLevel == 0 && "cannot splice tokens while lexing");
  assert(Begin.BacktrackDepth == BacktrackPositions.size() &&
         "a backtrack position enabled since the mark is still active");
  if (!isBacktrackEnabled()) {
    // Nothing re-reads the replaced tokens: the expansion goes in front of the
    // tokens that follow them.
    EnterCachingLexMode();
    CachedTokens.insert(CachedTokens.begin() + CachedLexPos, Expansion.begin(),
                        Expansion.end());
    return;
  }

  CachedTokensTy::size_type B = Begin.CacheIndex, E = CachedLexPos;
  assert(B < E && B >= LastBacktrackPos().first &&
         "the replaced tokens start before the innermost backtrack position");
  SourceLocation FirstLoc = CachedTokens[B].getLocation();
  SourceLocation LastLoc = CachedTokens[E - 1].getLastLoc();
  CachedTokensTy::size_type Tail = CachedTokens.size() - E;
  CachedTokens.erase(CachedTokens.begin() + B, CachedTokens.begin() + E);
  CachedTokens.insert(CachedTokens.begin() + B, Expansion.begin(),
                      Expansion.end());
  CachedLexPos = B;
  if (isUnannotatedBacktrackEnabled())
    spliceUnannotatedBacktrackTokens(FirstLoc, LastLoc, Tail, Expansion);
}

void Preprocessor::spliceUnannotatedBacktrackTokens(
    SourceLocation FirstLoc, SourceLocation LastLoc,
    CachedTokensTy::size_type Tail, ArrayRef<Token> Expansion) {
  // The tokens after the run are unread, so never annotated, and every token
  // lexed is appended to the innermost copy as to the cache: the run ends Tail
  // tokens before the end of the innermost copy. A copy holds unannotated
  // tokens where the cache may hold an annotation, so the start of the run is
  // found by its location.
  CachedTokensTy::size_type FromEnd = Tail;
  for (auto It = UnannotatedBacktrackTokens.rbegin(),
            End = UnannotatedBacktrackTokens.rend();
       It != End; ++It) {
    auto &[Toks, NumSnapshot] = *It;
    bool Found = Toks.size() > FromEnd &&
                 Toks[Toks.size() - FromEnd - 1].getLastLoc() == LastLoc;
    CachedTokensTy::size_type E = Toks.size() - FromEnd, B = E;
    while (Found && Toks[B - 1].getLocation() != FirstLoc)
      Found = --B != 0;
    assert(Found && "the replaced tokens are not in a backtrack copy");
    if (!Found)
      return;
    --B;
    Toks.erase(Toks.begin() + B, Toks.begin() + E);
    Toks.insert(Toks.begin() + B, Expansion.begin(), Expansion.end());

    // The first NumSnapshot tokens of this copy were cached when it was taken,
    // so they are also at the end of the next outer copy (the first one
    // possibly as several unannotated tokens); the others reach it when this
    // backtrack position ends.
    if (B >= NumSnapshot)
      return;
    if (E <= NumSnapshot) {
      FromEnd = NumSnapshot - E;
      NumSnapshot = NumSnapshot - (E - B) + Expansion.size();
    } else {
      // The run continues past the snapshot: the outer copy holds its start,
      // and receives the whole expansion now.
      FromEnd = 0;
      NumSnapshot = B + Expansion.size();
    }
  }
}

Preprocessor::CachedTokensTy Preprocessor::PopUnannotatedBacktrackTokens() {
  assert(isUnannotatedBacktrackEnabled() && "missing unannotated tokens?");
  auto [UnannotatedTokens, NumCachedToks] =
      std::move(UnannotatedBacktrackTokens.back());
  UnannotatedBacktrackTokens.pop_back();
  // If another unannotated backtrack is active, propagate any tokens that were
  // lexed (not cached) since EnableBacktrackAtThisPos was last called.
  if (isUnannotatedBacktrackEnabled())
    UnannotatedBacktrackTokens.back().first.append(
        UnannotatedTokens.begin() + NumCachedToks, UnannotatedTokens.end());
  return std::move(UnannotatedTokens);
}

// Disable the last EnableBacktrackAtThisPos call.
void Preprocessor::CommitBacktrackedTokens() {
  assert(isBacktrackEnabled() && "EnableBacktrackAtThisPos was not called!");
  auto [BacktrackPos, Unannotated] = LastBacktrackPos();
  BacktrackPositions.pop_back();
  if (Unannotated)
    PopUnannotatedBacktrackTokens();
}

// Make Preprocessor re-lex the tokens that were lexed since
// EnableBacktrackAtThisPos() was previously called.
void Preprocessor::Backtrack() {
  assert(isBacktrackEnabled() && "EnableBacktrackAtThisPos was not called!");
  auto [BacktrackPos, Unannotated] = LastBacktrackPos();
  BacktrackPositions.pop_back();
  CachedLexPos = BacktrackPos;
  if (Unannotated) {
    CachedTokensTy Toks = PopUnannotatedBacktrackTokens();
    assert(CachedTokens.size() >= BacktrackPos && "Confused caching.");
    CachedTokens.truncate(BacktrackPos);
    CachedTokens.append(Toks.begin(), Toks.end());
  }
  recomputeCurLexerKind();
}

void Preprocessor::fireCachedTokenWatches(SourceLocation Loc) {
  while (!CachedTokenWatches.empty() &&
         CachedTokenWatches.back().first == Loc) {
    llvm::unique_function<void()> F =
        std::move(CachedTokenWatches.back().second);
    CachedTokenWatches.pop_back();
    F();
  }
}

void Preprocessor::CachingLex(Token &Result) {
  if (!InCachingLexMode())
    return;

  // The assert in EnterCachingLexMode should prevent this from happening.
  assert(LexLevel == 1 &&
         "should not use token caching within the preprocessor");

  if (CachedLexPos < CachedTokens.size()) {
    Result = CachedTokens[CachedLexPos++];
    Result.setFlag(Token::IsReinjected);
    if (LLVM_UNLIKELY(!CachedTokenWatches.empty()))
      fireCachedTokenWatches(Result.getLocation());
    return;
  }

  ExitCachingLexMode();
  Lex(Result);

  if (isBacktrackEnabled()) {
    // Cache the lexed token.
    EnterCachingLexModeUnchecked();
    CachedTokens.push_back(Result);
    ++CachedLexPos;
    if (isUnannotatedBacktrackEnabled())
      UnannotatedBacktrackTokens.back().first.push_back(Result);
    return;
  }

  if (CachedLexPos < CachedTokens.size()) {
    EnterCachingLexModeUnchecked();
  } else {
    // All cached tokens were consumed.
    CachedTokens.clear();
    CachedLexPos = 0;
  }
}

void Preprocessor::EnterCachingLexMode() {
  // The caching layer sits on top of all the other lexers, so it's incorrect
  // to cache tokens while inside a nested lex action. The cached tokens would
  // be retained after returning to the enclosing lex action and, at best,
  // would appear at the wrong position in the token stream.
  assert(LexLevel == 0 &&
         "entered caching lex mode while lexing something else");

  if (InCachingLexMode())
    return;

  EnterCachingLexModeUnchecked();
}

void Preprocessor::EnterCachingLexModeUnchecked() {
  assert(!InCachingLexMode() && "already in caching lex mode");
  PushIncludeMacroStack();
  CurLexerCallback = CLK_CachingLexer;
}


const Token &Preprocessor::PeekAhead(unsigned N) {
  assert(CachedLexPos + N > CachedTokens.size() && "Confused caching.");
  ExitCachingLexMode();
  for (size_t C = CachedLexPos + N - CachedTokens.size(); C > 0; --C) {
    CachedTokens.push_back(Token());
    Lex(CachedTokens.back());
    if (isUnannotatedBacktrackEnabled())
      UnannotatedBacktrackTokens.back().first.push_back(CachedTokens.back());
  }
  EnterCachingLexMode();
  return CachedTokens.back();
}

void Preprocessor::AnnotatePreviousCachedTokens(const Token &Tok) {
  assert(Tok.isAnnotation() && "Expected annotation token");
  assert(CachedLexPos != 0 && "Expected to have some cached tokens");
  assert(CachedTokens[CachedLexPos-1].getLastLoc() == Tok.getAnnotationEndLoc()
         && "The annotation should be until the most recent cached token");

  // Start from the end of the cached tokens list and look for the token
  // that is the beginning of the annotation token.
  for (CachedTokensTy::size_type i = CachedLexPos; i != 0; --i) {
    CachedTokensTy::iterator AnnotBegin = CachedTokens.begin() + i-1;
    if (AnnotBegin->getLocation() == Tok.getLocation()) {
      assert((!isBacktrackEnabled() || LastBacktrackPos().first <= i) &&
             "The backtrack pos points inside the annotated tokens!");
      // Replace the cached tokens with the single annotation token.
      if (i < CachedLexPos)
        CachedTokens.erase(AnnotBegin + 1, CachedTokens.begin() + CachedLexPos);
      *AnnotBegin = Tok;
      CachedLexPos = i;
      return;
    }
  }
}

bool Preprocessor::IsPreviousCachedToken(const Token &Tok) const {
  // There's currently no cached token...
  if (!CachedLexPos)
    return false;

  const Token LastCachedTok = CachedTokens[CachedLexPos - 1];
  if (LastCachedTok.getKind() != Tok.getKind())
    return false;

  SourceLocation::IntTy RelOffset = 0;
  if ((!getSourceManager().isInSameSLocAddrSpace(
          Tok.getLocation(), getLastCachedTokenLocation(), &RelOffset)) ||
      RelOffset)
    return false;

  return true;
}

void Preprocessor::ReplacePreviousCachedToken(ArrayRef<Token> NewToks) {
  assert(CachedLexPos != 0 && "Expected to have some cached tokens");
  CachedTokens.insert(CachedTokens.begin() + CachedLexPos - 1, NewToks.begin(),
                      NewToks.end());
  CachedTokens.erase(CachedTokens.begin() + CachedLexPos - 1 + NewToks.size());
  CachedLexPos += NewToks.size() - 1;
}

/// The tail of a copy of \p CopySize cached tokens that holds the \p Unread
/// cached tokens not read yet, if it holds them all (they were lexed while
/// the copy was being made).
static bool unreadTail(size_t CopySize, size_t Unread, size_t &Begin) {
  if (CopySize < Unread)
    return false;
  Begin = CopySize - Unread;
  return true;
}

void Preprocessor::eraseUnreadCachedTokens(size_t N) {
  size_t Unread = CachedTokens.size() - CachedLexPos;
  N = std::min(N, Unread);
  for (auto &[Copy, Pos] : UnannotatedBacktrackTokens) {
    size_t Begin;
    if (unreadTail(Copy.size(), Unread, Begin))
      Copy.erase(Copy.begin() + Begin, Copy.begin() + Begin + N);
  }
  CachedTokens.erase(CachedTokens.begin() + CachedLexPos,
                     CachedTokens.begin() + CachedLexPos + N);
}

void Preprocessor::replaceUnreadCachedTokens(ArrayRef<Token> Toks) {
  size_t Unread = CachedTokens.size() - CachedLexPos;
  for (auto &[Copy, Pos] : UnannotatedBacktrackTokens) {
    size_t Begin;
    if (unreadTail(Copy.size(), Unread, Begin)) {
      Copy.erase(Copy.begin() + Begin, Copy.end());
      Copy.append(Toks.begin(), Toks.end());
    }
  }
  CachedTokens.erase(CachedTokens.begin() + CachedLexPos, CachedTokens.end());
  CachedTokens.append(Toks.begin(), Toks.end());
  if (!Toks.empty() && !InCachingLexMode())
    EnterCachingLexMode();
}
