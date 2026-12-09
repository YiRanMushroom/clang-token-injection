//===--- TokenSequenceCompletion.cpp - Completion in ^^{ ... } ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "TokenSequenceCompletion.h"
#include "CodeComplete.h"
#include "ParsedAST.h"
#include "SourceCode.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Lex/Preprocessor.h"
#include "llvm/ADT/STLExtras.h"

namespace clang {
namespace clangd {

TokenSequenceInjections collectTokenSequenceInjections(ParsedAST &AST) {
  TokenSequenceInjections Result;
  const SourceManager &SM = AST.getSourceManager();
  const Preprocessor &PP = AST.getPreprocessor();
  FileID Main = SM.getMainFileID();
  Result.Contents = SM.getBufferData(Main).str();

  struct Literal {
    unsigned LBrace, RBrace;
    std::optional<unsigned> Point;
  };
  std::vector<Literal> Literals;
  for (SourceRange Braces : PP.getTokenSequenceLiterals()) {
    if (!Braces.getBegin().isFileID() || !Braces.getEnd().isFileID())
      continue;
    auto [BeginFID, Begin] = SM.getDecomposedLoc(Braces.getBegin());
    auto [EndFID, End] = SM.getDecomposedLoc(Braces.getEnd());
    if (BeginFID != Main || EndFID != Main || End <= Begin)
      continue;
    Literals.push_back({Begin, End, std::nullopt});
  }
  llvm::sort(Literals, [](const Literal &A, const Literal &B) {
    return A.LBrace < B.LBrace;
  });
  Literals.erase(llvm::unique(Literals,
                              [](const Literal &A, const Literal &B) {
                                return A.LBrace == B.LBrace;
                              }),
                 Literals.end());

  for (const Preprocessor::TokenSequenceInjection &Injection :
       PP.getTokenSequenceInjections()) {
    auto [PointFID, Point] =
        SM.getDecomposedLoc(SM.getFileLoc(Injection.Point));
    if (PointFID != Main)
      continue;
    for (SourceLocation Spelling : Injection.Spellings) {
      if (!Spelling.isFileID())
        continue;
      auto [FID, Off] = SM.getDecomposedLoc(Spelling);
      if (FID != Main)
        continue;
      // The innermost literal around the token: the last one that starts
      // before it and ends after it.
      Literal *In = nullptr;
      for (Literal &L : Literals) {
        if (L.LBrace >= Off)
          break;
        if (Off < L.RBrace)
          In = &L;
      }
      if (In && !In->Point)
        In->Point = Point;
    }
  }
  for (const Literal &L : Literals)
    if (L.Point)
      Result.Literals.push_back({L.LBrace, L.RBrace, *L.Point});
  return Result;
}

void TokenSequenceInjectionStore::update(PathRef File,
                                         TokenSequenceInjections Injections) {
  auto Shared =
      std::make_shared<const TokenSequenceInjections>(std::move(Injections));
  std::lock_guard<std::mutex> Lock(Mu);
  Files[File] = std::move(Shared);
}

std::shared_ptr<const TokenSequenceInjections>
TokenSequenceInjectionStore::get(PathRef File) const {
  std::lock_guard<std::mutex> Lock(Mu);
  auto It = Files.find(File);
  return It == Files.end() ? nullptr : It->second;
}

/// Stands for an interpolation \( ... ) in the text put at the injection
/// point: a name, which fits where a name or an expression is.
static constexpr llvm::StringLiteral InterpolationName = "__interpolation";

std::optional<SplicedCompletion>
spliceAtInjection(llvm::StringRef Contents, size_t Offset,
                  const TokenSequenceInjections &Injections) {
  if (Injections.Literals.empty() || Offset > Contents.size())
    return std::nullopt;
  // The text the two files have in common at their start and their end.
  llvm::StringRef Old = Injections.Contents;
  size_t Common = 0, Max = std::min(Old.size(), Contents.size());
  while (Common < Max && Old[Common] == Contents[Common])
    ++Common;
  size_t CommonEnd = 0;
  while (CommonEnd < Max - Common &&
         Old[Old.size() - 1 - CommonEnd] ==
             Contents[Contents.size() - 1 - CommonEnd])
    ++CommonEnd;
  auto Map = [&](size_t Off) -> std::optional<size_t> {
    if (Off < Common)
      return Off;
    if (Off >= Old.size() - CommonEnd)
      return Off - Old.size() + Contents.size();
    return std::nullopt;
  };

  // The innermost literal around the cursor.
  std::optional<size_t> LBrace, Point;
  for (const TokenSequenceInjections::Literal &L : Injections.Literals) {
    auto B = Map(L.LBrace), E = Map(L.RBrace), P = Map(L.Point);
    if (!B || !E || !P || *B >= Offset || Offset > *E)
      continue;
    if (!LBrace || *B > *LBrace) {
      LBrace = *B;
      Point = *P;
    }
  }
  if (!LBrace)
    return std::nullopt;

  // The literal's text before the cursor, an interpolation replaced by a
  // name. In an interpolation, the cursor is in an expression of the scope
  // of the literal: the parser completes it there.
  llvm::StringRef Text = Contents.slice(*LBrace + 1, Offset);
  std::string Prefix;
  for (size_t I = 0; I < Text.size(); ++I) {
    if (Text[I] != '\\') {
      Prefix += Text[I];
      continue;
    }
    size_t J = I + 1;
    while (J < Text.size() && Text[J] == '^')
      ++J;
    if (J == Text.size())
      return std::nullopt; // the cursor right after '\'
    if (Text[J] != '(') {
      Prefix += Text[I];
      continue;
    }
    unsigned Depth = 0;
    size_t K = J;
    for (; K < Text.size(); ++K) {
      if (Text[K] == '(')
        ++Depth;
      else if (Text[K] == ')' && --Depth == 0)
        break;
    }
    if (K == Text.size())
      return std::nullopt; // the cursor in the interpolation
    Prefix += ' ';
    Prefix += InterpolationName;
    Prefix += ' ';
    I = K;
  }

  SplicedCompletion Result;
  Result.Contents = Contents.take_front(*Point).str();
  Result.Contents += '\n';
  Result.Contents += Prefix;
  Result.Offset = Result.Contents.size();
  Result.Contents += '\n';
  Result.Contents += Contents.drop_front(*Point);
  return Result;
}

void mapSplicedCompletion(CodeCompleteResult &Result, llvm::StringRef Contents,
                          size_t Offset) {
  // The name being written is the same at both places.
  size_t Begin = Offset, End = Offset;
  while (Begin != 0 && isAsciiIdentifierContinue(Contents[Begin - 1]))
    --Begin;
  while (End != Contents.size() && isAsciiIdentifierContinue(Contents[End]))
    ++End;
  Range Insert{offsetToPosition(Contents, Begin),
               offsetToPosition(Contents, Offset)};
  Range Replace{Insert.start, offsetToPosition(Contents, End)};
  if (Result.InsertRange)
    Result.InsertRange = Insert;
  if (Result.ReplaceRange)
    Result.ReplaceRange = Replace;
  for (CodeCompletion &C : Result.Completions) {
    C.CompletionInsertRange = Insert;
    if (C.CompletionReplaceRange)
      C.CompletionReplaceRange = Replace;
    // Edits of the copy elsewhere than the name ('.' to '->').
    C.FixIts.clear();
  }
}

} // namespace clangd
} // namespace clang
