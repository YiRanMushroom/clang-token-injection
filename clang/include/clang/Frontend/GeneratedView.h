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

/// The generated view of the translation unit \p S parsed, laid out by
/// clang-format with the style that applies to \p SourcePath (the
/// .clang-format found from its directory in \p FS; LLVM if none). Empty if
/// token injection is off. \p Lines, if given, gets the line (from 1) of
/// each generated or changed declaration, with its key
/// (TokenInjectionDump::viewKey).
std::string
generatedView(Sema &S, StringRef SourcePath, llvm::vfs::FileSystem &FS,
              std::vector<std::pair<unsigned, std::string>> *Lines = nullptr);

/// The line map written beside a view at \p ViewPath: "<line>\t<key>"
/// per declaration.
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
