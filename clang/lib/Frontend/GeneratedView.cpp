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
#include "llvm/Support/IOSandbox.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/VirtualFileSystem.h"
#include "llvm/Support/raw_ostream.h"

using namespace clang;

std::string clang::generatedViewLinesPath(StringRef ViewPath) {
  return (ViewPath + ".lines").str();
}

std::string
clang::generatedView(Sema &S, StringRef SourcePath, llvm::vfs::FileSystem &FS,
                     std::vector<std::pair<unsigned, std::string>> *Lines) {
  if (!S.getLangOpts().TokenInjection)
    return {};
  TokenInjectionDump *Dump = S.TokenInjection().getClassFinalDump();
  if (!Dump)
    return {};
  std::string Code;
  llvm::raw_string_ostream OS(Code);
  SmallVector<TokenInjectionDump::ViewEntry, 0> Entries;
  Dump->printGeneratedView(OS, SourcePath, Lines ? &Entries : nullptr);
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
    R = tooling::Replacements();
    Formatted = Code;
  }
  if (Lines) {
    // The offsets in the formatted text, then their lines.
    StringRef Text = *Formatted;
    for (const TokenInjectionDump::ViewEntry &E : Entries) {
      unsigned Offset = R.getShiftedCodePosition(E.Offset);
      // The entry is the start of a line in the unformatted text: the first
      // character that is not a space.
      while (Offset < Text.size() && (Text[Offset] == ' ' || Text[Offset] == '\n'))
        ++Offset;
      Lines->push_back({1 + unsigned(Text.take_front(Offset).count('\n')),
                        E.Key});
    }
  }
  return std::move(*Formatted);
}

void clang::writeGeneratedView(Sema &S, StringRef Path, StringRef SourcePath,
                               llvm::vfs::FileSystem &FS) {
  std::vector<std::pair<unsigned, std::string>> Lines;
  std::string View = generatedView(S, SourcePath, FS, &Lines);
  if (Path == "-") {
    llvm::outs() << View;
    llvm::outs().flush();
    return;
  }
  std::string Map;
  for (const auto &[Line, Key] : Lines)
    Map += (Twine(Line) + "\t" + Key + "\n").str();
  StringRef Dir = llvm::sys::path::parent_path(Path);
  std::error_code EC;
  if (!Dir.empty())
    EC = llvm::sys::fs::create_directories(Dir);
  std::string Failed = Path.str();
  if (!EC) {
    std::string LinesPath = generatedViewLinesPath(Path);
    // Each through a file of its own, renamed into place: the build and
    // clangd may write the same view (spec 18.3).
    auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
    for (auto [P, Text] : {std::pair<StringRef, StringRef>(Path, View),
                           std::pair<StringRef, StringRef>(LinesPath, Map)}) {
      SmallString<256> Tmp;
      int FD;
      EC = llvm::sys::fs::createUniqueFile(P + ".%%%%%%", FD, Tmp,
                                           llvm::sys::fs::OF_Text);
      if (!EC) {
        {
          llvm::raw_fd_ostream File(FD, /*shouldClose=*/true);
          File << Text;
        }
        EC = llvm::sys::fs::rename(Tmp, P);
        if (EC)
          llvm::sys::fs::remove(Tmp);
      }
      if (EC) {
        Failed = P.str();
        break;
      }
    }
    if (!EC)
      return;
  }
  S.Diag(SourceLocation(), diag::err_fe_unable_to_open_output)
      << Failed << EC.message();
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
