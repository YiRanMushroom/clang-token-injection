//===--- GeneratedView.h - Writes the generated view ------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// gcpp's generated view (recon/spec/behavior.md 18.3): -fprint-generated
/// writes what blocks, macros, decorators and replace produced in the
/// translation unit as C++ source, laid out by clang-format. clangd writes
/// the same view (GEN-VIEW-CLANGD).
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_FRONTEND_GENERATEDVIEW_H
#define LLVM_CLANG_FRONTEND_GENERATEDVIEW_H

#include "clang/Basic/LLVM.h"
#include "llvm/ADT/StringRef.h"
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace llvm::vfs {
class FileSystem;
} // namespace llvm::vfs

namespace clang {

class ASTConsumer;
class Sema;

/// An entry of a view's line map: the declaration with the key Key
/// (TokenInjectionDump::viewKey) starts on Line (from 1); with a Column
/// (from 1), a name there refers to it.
struct GeneratedViewLine {
  unsigned Line;
  unsigned Column;
  std::string Key;
  /// A declaration the view shows without having generated or changed it.
  bool Shown = false;
};

/// The generated view of the translation unit \p S parsed, laid out by
/// clang-format with the style that applies to \p SourcePath (the
/// .clang-format found from its directory in \p FS; LLVM if none). Empty if
/// token injection is off. \p Lines, if given, gets the line of each
/// generated or changed declaration, and the place of each name that refers
/// to a declaration.
std::string generatedView(Sema &S, StringRef SourcePath,
                          llvm::vfs::FileSystem &FS,
                          std::vector<GeneratedViewLine> *Lines = nullptr);

/// The line map written beside a view at \p ViewPath: "<line>\t<key>" per
/// declaration, "<line>\t<column>\t=<key>" per name that refers to one.
std::string generatedViewLinesPath(StringRef ViewPath);

/// Writes the view to \p Path (stdout: "-"), creating its directory, and
/// beside a file its line map; a diagnostic of \p S if it cannot.
void writeGeneratedView(Sema &S, StringRef Path, StringRef SourcePath,
                        llvm::vfs::FileSystem &FS);

/// The consumer that makes Sema keep what the view needs and writes it to
/// \p Path at the end of the translation unit (-fprint-generated=<Path>).
std::unique_ptr<ASTConsumer>
createGeneratedViewWriter(std::string Path, std::string SourcePath,
                          llvm::vfs::FileSystem &FS);

} // namespace clang

#endif // LLVM_CLANG_FRONTEND_GENERATEDVIEW_H
