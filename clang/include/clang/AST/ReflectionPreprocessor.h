//===--- ReflectionPreprocessor.h - Preprocessor reflections ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The operand of a Preprocessor reflection (recon/spec/behavior.md 3.9): a
// preprocessor context, or one of its three parts (the macro definitions, the
// translation unit, the evaluation place).
//
// A context taken in the translation unit being compiled is its point (a
// source location) and the value of __COUNTER__ there; its macro definitions
// are found from the point and the preprocessor's macro directive history
// (PreprocessorDefinitionsSource), so taking a context copies nothing. When a
// context or its macro definitions are written to an AST file, the macro
// definitions are written out as text (preprocessor_definitions), and the
// reader gets a node holding them.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_REFLECTIONPREPROCESSOR_H
#define LLVM_CLANG_AST_REFLECTIONPREPROCESSOR_H

#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include <cstdint>
#include <optional>

namespace clang {

class ASTContext;

class ReflectedPreprocessorPart {
public:
  enum PartKind : std::uint8_t {
    /// current_preprocessor_context().
    Context,
    /// macro_definitions_of(c).
    MacroDefinitions,
    /// translation_unit_of(c): a __COUNTER__.
    TranslationUnit,
    /// evaluation_place_of(c): __FILE__ and __LINE__.
    EvaluationPlace,
    /// A place in the tokens after a consteval block or a macro call
    /// (current_input, spec 2.9): an input session and the number of tokens
    /// before the place. Usable only while the session lasts.
    InputPlace,
  };

  /// One macro as preprocessor_definitions gives it: the name with the
  /// parameter list of a function-like macro, and the replacement list with
  /// its tokens separated by single spaces.
  struct Definition {
    StringRef Name;
    StringRef Replacement;
  };

private:
  PartKind Part;
  /// Of the translation unit being compiled, not read from an AST file: the
  /// macro definitions come from the preprocessor's history at Point, the
  /// counter is the preprocessor's own.
  bool Live;
  /// Context, MacroDefinitions (live), EvaluationPlace: the point.
  SourceLocation Point;
  /// Context, TranslationUnit: the value of __COUNTER__ when it was taken.
  unsigned Counter;
  /// TranslationUnit read from an AST file: the next value of its counter.
  mutable unsigned NextCounter;
  /// A number of its own, for mangling.
  unsigned Serial;
  /// InputPlace: the input session (0: an empty input).
  unsigned InputSession = 0;
  /// Context, MacroDefinitions not live: the definitions read.
  ArrayRef<Definition> Defs;
  /// Context, EvaluationPlace not live: the presumed file name and line of
  /// the point where it was taken (what __FILE__ and __LINE__ gave there).
  StringRef PlaceFile;
  unsigned PlaceLine = 0;
  /// The definitions of a live node once computed.
  mutable std::optional<ArrayRef<Definition>> LiveDefs;
  /// Context: its parts, made on first use so that the same part is given
  /// every time (a translation unit from an AST file counts on).
  mutable const ReflectedPreprocessorPart *Parts[3] = {};

  ReflectedPreprocessorPart(PartKind Part, bool Live, SourceLocation Point,
                            unsigned Counter, ArrayRef<Definition> Defs,
                            unsigned Serial)
      : Part(Part), Live(Live), Point(Point), Counter(Counter),
        NextCounter(Counter), Serial(Serial), Defs(Defs) {}

public:
  /// A part of the translation unit being compiled.
  static const ReflectedPreprocessorPart *
  createLive(const ASTContext &C, PartKind Part, SourceLocation Point,
             unsigned Counter);

  /// A part read from an AST file. \p Defs (Context, MacroDefinitions) is
  /// copied into the ASTContext.
  static const ReflectedPreprocessorPart *
  createRead(const ASTContext &C, PartKind Part, SourceLocation Point,
             unsigned Counter, ArrayRef<Definition> Defs,
             StringRef PlaceFile = {}, unsigned PlaceLine = 0);

  /// The place \p Offset tokens into the input session \p Session (0: an
  /// empty input); \p Point is the location of the token there, if any.
  static const ReflectedPreprocessorPart *
  createInputPlace(const ASTContext &C, unsigned Session, unsigned Offset,
                   SourceLocation Point);

  PartKind getPart() const { return Part; }
  /// InputPlace: the session, and the number of tokens before the place.
  unsigned getInputSession() const { return InputSession; }
  unsigned getInputOffset() const { return Counter; }
  bool isLive() const { return Live; }
  SourceLocation getPoint() const { return Point; }
  unsigned getCounter() const { return Counter; }
  unsigned getNextCounter() const { return NextCounter; }
  unsigned getSerial() const { return Serial; }

  /// The part \p Kind (not Context) of this context.
  const ReflectedPreprocessorPart *getPartOf(const ASTContext &C,
                                             PartKind Kind) const;

  /// Context, MacroDefinitions: the macros, as preprocessor_definitions gives
  /// them (a live node asks the ASTContext's PreprocessorDefinitionsSource
  /// once; none without one). The strings live as long as the ASTContext.
  ArrayRef<Definition> getDefinitions(const ASTContext &C) const;

  /// Context, EvaluationPlace: the presumed file name and line of the point
  /// (of a live node: at its expansion location). The string lives as long
  /// as the ASTContext.
  std::pair<StringRef, unsigned> getPlace(const ASTContext &C) const;

  /// TranslationUnit read from an AST file: the next value of its
  /// __COUNTER__, which advances.
  unsigned takeCounter() const { return NextCounter++; }

  /// The name of a part, for diagnostics ("preprocessor context", ...).
  static llvm::StringRef getPartName(PartKind Kind);
};

/// What the AST asks of the preprocessor about macro definitions;
/// implemented by Sema, which has the Preprocessor, and set on the
/// ASTContext (ASTContext::setPreprocessorDefinitionsSource).
class PreprocessorDefinitionsSource {
public:
  virtual ~PreprocessorDefinitionsSource();

  /// The macros defined at \p Point, except the ones whose value the
  /// implementation computes, as preprocessor_definitions gives them; the
  /// strings are allocated in the ASTContext.
  virtual void
  getDefinitionsAt(SourceLocation Point,
                   llvm::SmallVectorImpl<ReflectedPreprocessorPart::Definition>
                       &Out) = 0;
};

} // namespace clang

#endif // LLVM_CLANG_AST_REFLECTIONPREPROCESSOR_H
