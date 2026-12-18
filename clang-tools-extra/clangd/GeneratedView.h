//===--- GeneratedView.h - The generated view of a file ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// gcpp's generated view in clangd (recon/spec/behavior.md 18.3): the
// background index writes it when it compiles a file whole (Background.cpp),
// into the build directory's gcpp/generated/ as the gcpp CMake package names
// it; go-to-definition and hover read the line map beside it.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANGD_GENERATEDVIEW_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANGD_GENERATEDVIEW_H

#include "Compiler.h"
#include "clang/AST/Decl.h"
#include "clang/Tooling/CompilationDatabase.h"
#include "llvm/Support/Error.h"
#include "llvm/ADT/StringRef.h"
#include <optional>
#include <string>

namespace clang {
class Decl;
namespace clangd {

/// Where the view of the file of \p Cmd is:
/// <build directory>/gcpp/generated/<source path relative to the source
/// directory>.gen.cpp, the build directory being the one with the
/// CMakeCache.txt at or above the command's directory (its
/// CMAKE_HOME_DIRECTORY the source directory; a ".." is "__", as the
/// package writes it). None outside a CMake build.
std::optional<std::string>
generatedViewPath(const tooling::CompileCommand &Cmd);

/// Makes the directory of \p ViewPath and the .clangd of gcpp/generated
/// that turns diagnostics off there, if the package has not.
void prepareGeneratedViewDirectory(llvm::StringRef ViewPath);

/// The line (from 1) of \p D in the view at \p ViewPath of \p MainFile,
/// from its line map; none if the view does not show it, or is older than
/// \p MainFile (generatedViewIsStale), or there is none.
std::optional<unsigned> generatedViewLine(llvm::StringRef ViewPath,
                                          llvm::StringRef MainFile,
                                          const Decl *D);

/// The view at \p ViewPath is missing or older than \p MainFile.
bool generatedViewIsStale(llvm::StringRef ViewPath, llvm::StringRef MainFile);

/// \p D was made by token injection (a block, a decorator, a macro).
bool isGeneratedEntity(const NamedDecl &D, const SourceManager &SM);

/// Writes the view of \p Inputs' file to \p ViewPath now, from a compile
/// that reads the file whole (spec 18.3: go-to-definition refreshes a stale
/// view).
llvm::Error writeGeneratedViewNow(const ParseInputs &Inputs,
                                  llvm::StringRef ViewPath);

} // namespace clangd
} // namespace clang

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANGD_GENERATEDVIEW_H
