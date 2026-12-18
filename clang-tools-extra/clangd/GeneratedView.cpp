//===--- GeneratedView.cpp - The generated view of a file -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "GeneratedView.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/Frontend/FrontendActions.h"
#include "clang/Frontend/GeneratedView.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"

namespace clang {
namespace clangd {

std::optional<std::string>
generatedViewPath(const tooling::CompileCommand &Cmd) {
  namespace path = llvm::sys::path;
  llvm::SmallString<256> File(Cmd.Filename);
  if (!path::is_absolute(File)) {
    File = Cmd.Directory;
    path::append(File, Cmd.Filename);
  }
  path::remove_dots(File, /*remove_dot_dot=*/true);
  for (llvm::StringRef Dir = Cmd.Directory; !Dir.empty();
       Dir = path::parent_path(Dir)) {
    llvm::SmallString<256> Cache(Dir);
    path::append(Cache, "CMakeCache.txt");
    auto Buf = llvm::MemoryBuffer::getFile(Cache);
    if (!Buf)
      continue;
    llvm::StringRef Text = (*Buf)->getBuffer(), Source;
    while (!Text.empty()) {
      auto [Line, Rest] = Text.split('\n');
      Text = Rest;
      Line = Line.rtrim("\r");
      if (Line.consume_front("CMAKE_HOME_DIRECTORY:INTERNAL=")) {
        Source = Line;
        break;
      }
    }
    if (Source.empty())
      return std::nullopt;
    // The path from the source directory, as file(RELATIVE_PATH) gives it.
    llvm::SmallString<256> Root(Source);
    path::remove_dots(Root, /*remove_dot_dot=*/true);
    auto F = path::begin(File), FE = path::end(File);
    auto R = path::begin(Root), RE = path::end(Root);
    for (; F != FE && R != RE && *F == *R; ++F, ++R)
      ;
    llvm::SmallString<256> Rel;
    for (; R != RE; ++R)
      path::append(Rel, "__");
    for (; F != FE; ++F)
      path::append(Rel, *F);
    llvm::SmallString<256> View(Dir);
    path::append(View, "gcpp", "generated");
    path::append(View, Rel);
    View += ".gen.cpp";
    return std::string(View);
  }
  return std::nullopt;
}

void prepareGeneratedViewDirectory(llvm::StringRef ViewPath) {
  namespace path = llvm::sys::path;
  llvm::sys::fs::create_directories(path::parent_path(ViewPath));
  // gcpp/generated is the directory above the view's relative path: find it
  // from the view's path.
  llvm::StringRef Dir = ViewPath;
  while (!Dir.empty() && path::filename(Dir) != "generated")
    Dir = path::parent_path(Dir);
  if (Dir.empty())
    return;
  llvm::SmallString<256> Config(Dir);
  path::append(Config, ".clangd");
  if (llvm::sys::fs::exists(Config))
    return;
  std::error_code EC;
  llvm::raw_fd_ostream Out(Config, EC, llvm::sys::fs::OF_Text);
  if (!EC)
    Out << "# The generated views: for reading, not compiled.\n"
           "Diagnostics:\n  Suppress: '*'\n";
}

bool generatedViewIsStale(llvm::StringRef ViewPath, llvm::StringRef MainFile) {
  llvm::sys::fs::file_status View, Main;
  if (llvm::sys::fs::status(ViewPath, View) ||
      !llvm::sys::fs::exists(View))
    return true;
  return !llvm::sys::fs::status(MainFile, Main) &&
         View.getLastModificationTime() < Main.getLastModificationTime();
}

bool isGeneratedEntity(const NamedDecl &D, const SourceManager &SM) {
  SourceLocation L = D.getLocation();
  while (L.isMacroID()) {
    const SrcMgr::ExpansionInfo &E =
        SM.getSLocEntry(SM.getFileID(L)).getExpansion();
    if (E.isTokenInjectionExpansion())
      return true;
    L = E.getExpansionLocStart();
  }
  return false;
}

llvm::Error writeGeneratedViewNow(const ParseInputs &Inputs,
                                  llvm::StringRef ViewPath) {
  IgnoreDiagnostics IgnoreDiags;
  std::unique_ptr<CompilerInvocation> CI =
      buildCompilerInvocation(Inputs, IgnoreDiags);
  if (!CI)
    return llvm::createStringError("cannot build the compiler invocation");
  std::unique_ptr<CompilerInstance> Clang = prepareCompilerInstance(
      std::move(CI), /*Preamble=*/nullptr,
      llvm::MemoryBuffer::getMemBufferCopy(Inputs.Contents,
                                           Inputs.CompileCommand.Filename),
      Inputs.TFS->view(Inputs.CompileCommand.Directory), IgnoreDiags);
  if (!Clang || Clang->getFrontendOpts().Inputs.empty())
    return llvm::createStringError("cannot build the compiler instance");
  prepareGeneratedViewDirectory(ViewPath);
  Clang->getFrontendOpts().GeneratedViewFile = ViewPath.str();
  SyntaxOnlyAction Action;
  if (!Action.BeginSourceFile(*Clang, Clang->getFrontendOpts().Inputs[0]))
    return llvm::createStringError("cannot read the file");
  if (llvm::Error E = Action.Execute())
    return E;
  Action.EndSourceFile();
  return llvm::Error::success();
}

std::optional<unsigned> generatedViewLine(llvm::StringRef ViewPath,
                                          llvm::StringRef MainFile,
                                          const Decl *D) {
  if (generatedViewIsStale(ViewPath, MainFile))
    return std::nullopt;
  auto Buf = llvm::MemoryBuffer::getFile(generatedViewLinesPath(ViewPath));
  if (!Buf)
    return std::nullopt;
  std::string Key = TokenInjectionDump::viewKey(D);
  llvm::StringRef Text = (*Buf)->getBuffer();
  while (!Text.empty()) {
    auto [Line, Rest] = Text.split('\n');
    Text = Rest;
    auto [Number, LineKey] = Line.split('\t');
    unsigned N;
    if (LineKey == Key && !Number.getAsInteger(10, N))
      return N;
  }
  return std::nullopt;
}

} // namespace clangd
} // namespace clang
