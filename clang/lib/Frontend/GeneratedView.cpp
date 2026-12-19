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

namespace {
/// The end of the string or character literal or comment at \p I of \p S,
/// or \p I if none starts there.
size_t skipLiteralOrComment(StringRef S, size_t I) {
  if (S[I] == '"' || S[I] == '\'') {
    char Quote = S[I];
    for (size_t J = I + 1; J < S.size(); ++J) {
      if (S[J] == '\\')
        ++J;
      else if (S[J] == Quote)
        return J + 1;
    }
    return S.size();
  }
  if (S.substr(I).starts_with("//"))
    return std::min(S.find('\n', I), S.size());
  if (S.substr(I).starts_with("/*")) {
    size_t E = S.find("*/", I + 2);
    return E == StringRef::npos ? S.size() : E + 2;
  }
  return I;
}

/// The '}' that closes the '{' at \p Open of \p S (npos if none).
size_t matchingBrace(StringRef S, size_t Open) {
  unsigned Depth = 0;
  for (size_t I = Open; I < S.size();) {
    if (size_t E = skipLiteralOrComment(S, I); E != I) {
      I = E;
      continue;
    }
    if (S[I] == '{')
      ++Depth;
    else if (S[I] == '}' && --Depth == 0)
      return I;
    ++I;
  }
  return StringRef::npos;
}

/// Spec 18.3: each token sequence printed as a value ("^^{ ... }", on one
/// line) laid out like the code it holds: "^^{" ends its line, the tokens
/// follow in the layout of \p Style, "}" is on a line of its own. The whole
/// file is formatted afterwards, which indents them.
tooling::Replacements layOutTokenSequences(StringRef Code,
                                           const format::FormatStyle &Style,
                                           StringRef File) {
  tooling::Replacements R;
  for (size_t I = 0; I + 3 <= Code.size();) {
    if (size_t E = skipLiteralOrComment(Code, I); E != I) {
      I = E;
      continue;
    }
    if (!Code.substr(I).starts_with("^^{")) {
      ++I;
      continue;
    }
    size_t Close = matchingBrace(Code, I + 2);
    if (Close == StringRef::npos)
      break;
    StringRef Inner = Code.slice(I + 3, Close).trim();
    if (!Inner.empty()) {
      // The sequences inside first.
      std::string Text = Inner.str();
      if (llvm::Expected<std::string> T = tooling::applyAllReplacements(
              Text, layOutTokenSequences(Text, Style, File)))
        Text = std::move(*T);
      else
        llvm::consumeError(T.takeError());
      if (llvm::Expected<std::string> T = tooling::applyAllReplacements(
              Text, format::reformat(Style, Text,
                                     {tooling::Range(0, Text.size())}, File)))
        Text = std::move(*T);
      else
        llvm::consumeError(T.takeError());
      llvm::cantFail(R.add(tooling::Replacement(
          File, I, Close + 1 - I,
          "^^{\n" + StringRef(Text).trim().str() + "\n}")));
    }
    I = Close + 1;
  }
  return R;
}
} // namespace

std::string clang::generatedViewLinesPath(StringRef ViewPath) {
  return (ViewPath + ".lines").str();
}

std::string clang::generatedView(Sema &S, StringRef SourcePath,
                                 llvm::vfs::FileSystem &FS,
                                 std::vector<GeneratedViewLine> *Lines) {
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
  if (!Style->DisableFormat) {
    tooling::Replacements Layout =
        layOutTokenSequences(Code, *Style, SourcePath);
    if (llvm::Expected<std::string> Laid =
            tooling::applyAllReplacements(Code, Layout)) {
      for (TokenInjectionDump::ViewEntry &E : Entries)
        E.Offset = Layout.getShiftedCodePosition(E.Offset);
      Code = std::move(*Laid);
    } else {
      llvm::consumeError(Laid.takeError());
    }
  }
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
      // A declaration's entry is the start of a line in the unformatted
      // text: the first character that is not a space.
      if (!E.Reference)
        while (Offset < Text.size() &&
               (Text[Offset] == ' ' || Text[Offset] == '\n'))
          ++Offset;
      StringRef Before = Text.take_front(Offset);
      unsigned Line = 1 + unsigned(Before.count('\n'));
      unsigned Column = E.Reference ? unsigned(Offset - Before.rfind('\n')) : 0;
      Lines->push_back({Line, Column, E.Key});
    }
  }
  return std::move(*Formatted);
}

void clang::writeGeneratedView(Sema &S, StringRef Path, StringRef SourcePath,
                               llvm::vfs::FileSystem &FS) {
  std::vector<GeneratedViewLine> Lines;
  std::string View = generatedView(S, SourcePath, FS, &Lines);
  if (Path == "-") {
    llvm::outs() << View;
    llvm::outs().flush();
    return;
  }
  std::string Map;
  for (const GeneratedViewLine &L : Lines) {
    Map += Twine(L.Line).str() + "\t";
    if (L.Column)
      Map += Twine(L.Column).str() + "\t=";
    Map += L.Key + "\n";
  }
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
