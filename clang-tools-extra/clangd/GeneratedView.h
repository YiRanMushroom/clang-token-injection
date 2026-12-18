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
#include "ModulesBuilder.h"
#include "ParsedAST.h"
#include "Protocol.h"
#include "clang/AST/Decl.h"
#include "clang/Tooling/CompilationDatabase.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Chrono.h"
#include "llvm/Support/Error.h"
#include <memory>
#include <mutex>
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

/// The source file whose generated view is \p ViewPath (the inverse of
/// generatedViewPath), or std::nullopt if \p ViewPath is no view.
std::optional<std::string> generatedViewSource(llvm::StringRef ViewPath);

/// A name in the generated view, found in the source file's AST.
struct ViewReference {
  /// The name in the view.
  Range NameRange;
  /// Where the name is written in the source file, if it is (it was not
  /// generated).
  std::optional<Position> SourcePos;
  /// What the name refers to.
  std::vector<const NamedDecl *> Targets;
};

/// The name at \p Pos in the generated view \p ViewText (at \p ViewPath),
/// found in \p AST, the AST of the view's source file: the declaration the
/// view shows there comes from the view's line map, the name in it from its
/// place among the names spelled the same.
std::optional<ViewReference> referenceInView(ParsedAST &AST,
                                             llvm::StringRef ViewPath,
                                             llvm::StringRef ViewText,
                                             Position Pos);

/// The full ASTs of the source files of generated views, one per view, for
/// answering requests in a view. Unlike the AST of an open file they parse
/// the bodies of header functions (a preamble skips them), where code a header
/// generated may be, and they need no open source file.
class ViewSourceASTs {
public:
  /// Runs \p Action with the AST of \p View's source file parsed from
  /// \p Inputs (null if it cannot be built). The AST kept for \p View is used
  /// while its inputs are the same and the view has not been written since.
  void withAST(PathRef View, const ParseInputs &Inputs,
               llvm::function_ref<void(ParsedAST *)> Action);
  /// Drops the AST kept for \p View.
  void forget(PathRef View);

private:
  struct Entry {
    std::string Contents;
    std::vector<std::string> Command;
    llvm::sys::TimePoint<> ViewTime;
    /// The module files the AST reads; they live as long as it.
    std::unique_ptr<PrerequisiteModules> Modules;
    std::optional<ParsedAST> AST;
  };
  std::mutex Mutex;
  llvm::StringMap<Entry> Entries;
};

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
