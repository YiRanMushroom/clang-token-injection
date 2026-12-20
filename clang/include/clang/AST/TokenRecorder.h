//===--- TokenRecorder.h - The tokens of a translation unit -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// TokenRecorder, the token buffer of token reflections (-ftoken-reflections,
/// clang/docs/TokenInjection.rst): every token of the
/// translation unit as the parser receives it from the preprocessor the first
/// time (translation phase 7: macros expanded, '>>' one token, no annotation
/// tokens), once. Replays of backtracking and of late-parsed token caches are
/// not recorded again (Preprocessor::addTokenWatcher: LexLevel 0, not
/// IsReinjected).
///
/// A part of a declaration (a function body, a default argument, a class
/// definition) is a range of indices into this one buffer, found from the
/// source locations of its first and last token. The AST gives the locations
/// of most parts once they are parsed. The parts whose tokens the parser
/// caches and parses later (default arguments and default member
/// initializers in a class, member function bodies defined in a class) are
/// available as soon as they are cached, before they are parsed, so the
/// parser records their ranges here when it caches them
/// (TokenInjectionParser::onTokensOf).
///
/// With -ftoken-reflections an AST file (a PCH, clangd's preamble, a module)
/// stores the tokens recorded while it was built and the recorded parts
/// (ASTWriter, record TOKEN_REFLECTIONS). Reading it appends those tokens
/// (appendImported) and keeps the parts by the global ID of their
/// declaration, so the declarations are not deserialized for it.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_TOKENRECORDER_H
#define LLVM_CLANG_AST_TOKENRECORDER_H

#include "clang/AST/DeclBase.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Lex/Token.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/DenseMap.h"
#include <optional>
#include <utility>
#include <vector>

namespace clang {

class Decl;

class TokenRecorder {
public:
  /// The parts of declarations whose token ranges the parser records when
  /// it caches their tokens.
  enum class Part : unsigned {
    /// The default argument of a ParmVarDecl: the tokens after the '='.
    DefaultArgument,
    /// The default member initializer of a FieldDecl: '= e' gives e,
    /// '{ ... }' the braces and what is between them.
    DefaultMemberInitializer,
    /// The function-body of a FunctionDecl defined in its class, as written:
    /// from 'try', the ':' of the ctor-initializer or the '{' to the last
    /// '}'.
    FunctionBody,
    /// The declaration of a decorated entity as written after its decorators
    /// (std::meta::declaration_tokens_of): while the decorators run, what has
    /// been parsed; once the declaration ends, all of it. Keyed by the
    /// canonical declaration of the entity (of the templated declaration of
    /// a template). Recorded by TokenInjectionParser::DecoratedDeclaration.
    Declaration,
    /// The initializer of a variable (not a parameter or a data member) as
    /// written after its declarator: '= e' with the '=', '{ ... }' or
    /// '( ... )' (std::meta::initializer_tokens_of).
    Initializer,
  };

  /// An inclusive range of indices into the buffer.
  struct Range {
    unsigned First;
    unsigned Last;
  };

  /// Appends \p Tok, a token the parser receives for the first time.
  void record(const Token &Tok) {
    if (Tok.isAnnotation() || Tok.isOneOf(tok::eof, tok::eod))
      return;
    Tokens.push_back(Tok);
  }

  /// The index of the recorded token that starts at \p Loc, if any.
  std::optional<unsigned> find(SourceLocation Loc) const {
    indexNewTokens();
    auto It = Index.find(Loc.getRawEncoding());
    if (It == Index.end())
      return std::nullopt;
    return It->second;
  }

  /// The index of the last recorded token that starts at \p Loc, at the
  /// index \p From or after it, searched from the end: for a token recorded
  /// a short while ago, without the index find() builds.
  std::optional<unsigned> findRecent(SourceLocation Loc,
                                     unsigned From = 0) const {
    for (unsigned I = Tokens.size(); I > From; --I)
      if (Tokens[I - 1].getLocation() == Loc)
        return I - 1;
    return std::nullopt;
  }

  ArrayRef<Token> tokens() const { return Tokens; }

  /// The tokens of \p R.
  ArrayRef<Token> tokens(Range R) const {
    return ArrayRef<Token>(Tokens).slice(R.First, R.Last + 1 - R.First);
  }

  /// Appends the tokens \p Toks of an AST file; returns the index of the
  /// first. Their ranges are relative to it.
  unsigned appendImported(ArrayRef<Token> Toks) {
    unsigned Offset = Tokens.size();
    Tokens.insert(Tokens.end(), Toks.begin(), Toks.end());
    Imported.push_back({Offset, static_cast<unsigned>(Tokens.size())});
    return Offset;
  }

  /// Whether the token at index \p I comes from an AST file.
  bool isImported(unsigned I) const {
    for (const auto &[Begin, End] : Imported)
      if (I >= Begin && I < End)
        return true;
    return false;
  }

  /// Records the range of the part \p P of the declaration with the global
  /// ID \p GlobalID, read from an AST file.
  void setImportedPart(Part P, uint64_t GlobalID, Range R) {
    ImportedParts[{GlobalID, static_cast<unsigned>(P)}] = R;
  }

  /// Calls \p F(D, P, R) for each part recorded in this translation unit.
  template <class Fn> void forEachPart(Fn F) const {
    for (const auto &[Key, R] : Parts)
      F(Key.first, static_cast<Part>(Key.second), R);
  }

  /// Records the range of the part \p P of \p D.
  void setPart(Part P, const Decl *D, Range R) {
    Parts[{D, static_cast<unsigned>(P)}] = R;
  }

  /// The recorded range of the part \p P of \p D (this declaration only, not
  /// its redeclarations), if any.
  std::optional<Range> getPart(Part P, const Decl *D) const {
    auto It = Parts.find({D, static_cast<unsigned>(P)});
    if (It != Parts.end())
      return It->second;
    if (D->isFromASTFile()) {
      auto IIt = ImportedParts.find(
          {D->getGlobalID().getRawValue(), static_cast<unsigned>(P)});
      if (IIt != ImportedParts.end())
        return IIt->second;
    }
    return std::nullopt;
  }

private:
  /// Adds the tokens recorded since the last call to Index: it is only read
  /// by the features that ask for tokens, so recording does not build it.
  void indexNewTokens() const {
    for (; Indexed != Tokens.size(); ++Indexed)
      if (SourceLocation Loc = Tokens[Indexed].getLocation(); Loc.isValid())
        Index.try_emplace(Loc.getRawEncoding(), Indexed);
  }

  std::vector<Token> Tokens;
  /// The index of the first token that starts at each source location, for
  /// the first Indexed tokens.
  mutable llvm::DenseMap<SourceLocation::UIntTy, unsigned> Index;
  mutable unsigned Indexed = 0;
  llvm::DenseMap<std::pair<const Decl *, unsigned>, Range> Parts;
  /// The [begin, end) index ranges of the tokens read from AST files.
  std::vector<std::pair<unsigned, unsigned>> Imported;
  /// The parts read from AST files, by the global ID of the declaration.
  llvm::DenseMap<std::pair<uint64_t, unsigned>, Range> ImportedParts;
};

} // namespace clang

#endif // LLVM_CLANG_AST_TOKENRECORDER_H
