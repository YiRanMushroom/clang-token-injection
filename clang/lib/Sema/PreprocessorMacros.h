//===--- PreprocessorMacros.h - Preprocessor macros from code ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// recon/spec/behavior.md 3.9: the macro definitions of preprocessor contexts
// for the AST (PreprocessorDefinitionsSource) and the macros std::meta::
// preprocess replaces with (SemaPreprocessorMacros.cpp).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_SEMA_PREPROCESSORMACROS_H
#define LLVM_CLANG_LIB_SEMA_PREPROCESSORMACROS_H

#include "clang/AST/ReflectionPreprocessor.h"
#include "clang/Lex/MacroInfo.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/StringMap.h"
#include <memory>

namespace clang {

class IdentifierInfo;
class Sema;

class PreprocessorMacros final : public PreprocessorDefinitionsSource {
public:
  explicit PreprocessorMacros(Sema &S);
  ~PreprocessorMacros() override;

  void getDefinitionsAt(
      SourceLocation Point,
      SmallVectorImpl<ReflectedPreprocessorPart::Definition> &Out) override;

  /// The macro \p II names among the macro definitions \p Defs: from the
  /// preprocessor's history at the point of a live node, otherwise built
  /// from the text read (once per name), its tokens lexed in a buffer
  /// included at \p Loc.
  MacroDefinition lookup(const ReflectedPreprocessorPart *Defs,
                         const IdentifierInfo *II, SourceLocation Loc);

private:
  struct ReadMacros {
    llvm::StringMap<unsigned> Index;
    llvm::DenseMap<const IdentifierInfo *, MacroDefinition> Built;
  };
  MacroInfo *buildMacro(const ReflectedPreprocessorPart::Definition &D,
                        SourceLocation Loc);

  Sema &S;
  llvm::DenseMap<const ReflectedPreprocessorPart *, std::unique_ptr<ReadMacros>>
      Read;
};

} // namespace clang

#endif // LLVM_CLANG_LIB_SEMA_PREPROCESSORMACROS_H
