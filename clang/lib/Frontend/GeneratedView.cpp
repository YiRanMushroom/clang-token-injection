//===--- GeneratedView.cpp - Writes the generated view --------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/Frontend/GeneratedView.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/Basic/DiagnosticFrontend.h"
#include "clang/Format/Format.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaConsumer.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/VirtualFileSystem.h"
#include "llvm/Support/raw_ostream.h"

using namespace clang;

std::string clang::generatedView(Sema &S, StringRef SourcePath,
                                 llvm::vfs::FileSystem &FS) {
  if (!S.getLangOpts().TokenInjection)
    return {};
  TokenInjectionDump *Dump = S.TokenInjection().getClassFinalDump();
  if (!Dump)
    return {};
  std::string Code;
  llvm::raw_string_ostream OS(Code);
  Dump->printGeneratedView(OS, SourcePath);
  // The layout of the source's .clang-format (LLVM if none).
  llvm::Expected<format::FormatStyle> Style =
      format::getStyle(format::DefaultFormatStyle, SourcePath,
                       format::DefaultFallbackStyle, Code, &FS);
  if (!Style) {
    llvm::consumeError(Style.takeError());
    Style = format::getLLVMStyle();
  }
  Style->Language = format::FormatStyle::LK_Cpp;
  tooling::Replacements R = format::reformat(
      *Style, Code, {tooling::Range(0, Code.size())}, SourcePath);
  llvm::Expected<std::string> Formatted =
      tooling::applyAllReplacements(Code, R);
  if (!Formatted) {
    llvm::consumeError(Formatted.takeError());
    return Code;
  }
  return std::move(*Formatted);
}

void clang::writeGeneratedView(Sema &S, StringRef Path, StringRef SourcePath,
                               llvm::vfs::FileSystem &FS) {
  std::string View = generatedView(S, SourcePath, FS);
  if (Path == "-") {
    llvm::outs() << View;
    llvm::outs().flush();
    return;
  }
  StringRef Dir = llvm::sys::path::parent_path(Path);
  std::error_code EC;
  if (!Dir.empty())
    EC = llvm::sys::fs::create_directories(Dir);
  if (!EC) {
    llvm::raw_fd_ostream File(Path, EC, llvm::sys::fs::OF_Text);
    if (!EC) {
      File << View;
      return;
    }
  }
  S.Diag(SourceLocation(), diag::err_fe_unable_to_open_output)
      << Path << EC.message();
}

namespace {
class GeneratedViewWriter final : public SemaConsumer {
  std::string Path, SourcePath;
  llvm::vfs::FileSystem &FS;
  Sema *S = nullptr;

public:
  GeneratedViewWriter(std::string Path, std::string SourcePath,
                      llvm::vfs::FileSystem &FS)
      : Path(std::move(Path)), SourcePath(std::move(SourcePath)), FS(FS) {}

  void InitializeSema(Sema &Sema) override {
    S = &Sema;
    if (S->getLangOpts().TokenInjection)
      S->TokenInjection().recordForGeneratedView();
  }
  void ForgetSema() override { S = nullptr; }
  void HandleTranslationUnit(ASTContext &) override {
    if (S)
      writeGeneratedView(*S, Path, SourcePath, FS);
  }
};
} // namespace

std::unique_ptr<ASTConsumer>
clang::createGeneratedViewWriter(std::string Path, std::string SourcePath,
                                 llvm::vfs::FileSystem &FS) {
  return std::make_unique<GeneratedViewWriter>(std::move(Path),
                                               std::move(SourcePath), FS);
}
