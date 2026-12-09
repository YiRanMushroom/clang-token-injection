//===--- TokenSequenceCompletion.h - Completion in ^^{ ... } ----*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Code completion inside a token sequence literal ^^{ ... }
// (recon/spec/behavior.md 18). Without a recorded injection, the parser
// completes names of the scope where the literal is written. When the last
// full parse recorded where the literal's tokens were injected in place, the
// completion runs as if the cursor stood there: the literal's text up to the
// cursor is put at the injection point of a copy of the file, and completion
// runs at its end. As a header is analyzed through a file that includes it, a
// token sequence is completed through a place that injects it.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANGD_TOKENSEQUENCECOMPLETION_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANGD_TOKENSEQUENCECOMPLETION_H

#include "support/Path.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace clang {
namespace clangd {
class ParsedAST;
struct CodeCompleteResult;

/// The literals of a main file whose tokens a full parse injected in place.
struct TokenSequenceInjections {
  /// The main file the offsets refer to.
  std::string Contents;
  struct Literal {
    /// The offsets of the braces of the literal.
    unsigned LBrace, RBrace;
    /// The offset of the first injection point: the first token the injected
    /// tokens replace.
    unsigned Point;
  };
  /// Ordered by LBrace.
  std::vector<Literal> Literals;
};

/// What the full parse \p AST recorded (it records with
/// Preprocessor::setRecordTokenSequences).
TokenSequenceInjections collectTokenSequenceInjections(ParsedAST &AST);

/// The injections of the last full parse of each file, for completion.
class TokenSequenceInjectionStore {
public:
  void update(PathRef File, TokenSequenceInjections Injections);
  std::shared_ptr<const TokenSequenceInjections> get(PathRef File) const;

private:
  mutable std::mutex Mu;
  llvm::StringMap<std::shared_ptr<const TokenSequenceInjections>> Files;
};

/// A copy of the file with the literal's text before the cursor at the
/// injection point, and the cursor at its end.
struct SplicedCompletion {
  std::string Contents;
  size_t Offset;
};

/// The copy to complete in when \p Offset in \p Contents is in a literal with
/// a recorded injection point, not in an interpolation \( ... ) of it (that
/// is an expression of the scope where the literal is written). The offsets of
/// \p Injections are mapped to \p Contents through the text the two have in
/// common at their start and end, as an edit inside the literal leaves them.
std::optional<SplicedCompletion>
spliceAtInjection(llvm::StringRef Contents, size_t Offset,
                  const TokenSequenceInjections &Injections);

/// Puts the ranges of \p Result, computed in the copy, back at \p Offset of
/// \p Contents.
void mapSplicedCompletion(CodeCompleteResult &Result, llvm::StringRef Contents,
                          size_t Offset);

} // namespace clangd
} // namespace clang

#endif
