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

/// \p Code with \p R applied; \p Code itself if they do not apply.
std::string applied(const std::string &Code, const tooling::Replacements &R) {
  llvm::Expected<std::string> T = tooling::applyAllReplacements(Code, R);
  if (T)
    return std::move(*T);
  llvm::consumeError(T.takeError());
  return Code;
}

/// Each token sequence printed as a value ("^^{ ... }", on one line) laid
/// out like the code it holds: "^^{" ends its line, the tokens follow in the
/// layout of \p Style, "}" is on a line of its own. The whole file is
/// formatted afterwards, which indents them.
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
      Text = applied(Text, layOutTokenSequences(Text, Style, File));
      Text = applied(Text,
                     format::reformat(Style, Text,
                                      {tooling::Range(0, Text.size())}, File));
      llvm::cantFail(R.add(tooling::Replacement(
          File, I, Close + 1 - I,
          "^^{\n" + StringRef(Text).trim().str() + "\n}")));
    }
    I = Close + 1;
  }
  return R;
}

/// The layout of the .clang-format of \p SourcePath (LLVM if none), for
/// C++.
format::FormatStyle viewStyle(StringRef SourcePath, StringRef Code,
                              llvm::vfs::FileSystem &FS) {
  llvm::Expected<format::FormatStyle> Style =
      format::getStyle(format::DefaultFormatStyle, SourcePath,
                       format::DefaultFallbackStyle, Code, &FS);
  if (!Style) {
    llvm::consumeError(Style.takeError());
    Style = format::getLLVMStyle();
  }
  Style->Language = format::FormatStyle::LK_Cpp;
  return *Style;
}

/// The token sequences of \p Code laid out (see layOutTokenSequences), the
/// offsets of \p Entries moved with them.
void layOutView(std::string &Code, const format::FormatStyle &Style,
                StringRef SourcePath,
                MutableArrayRef<TokenInjectionDump::ViewEntry> Entries) {
  tooling::Replacements Layout = layOutTokenSequences(Code, Style, SourcePath);
  llvm::Expected<std::string> Laid =
      tooling::applyAllReplacements(Code, Layout);
  if (!Laid) {
    llvm::consumeError(Laid.takeError());
    return;
  }
  for (TokenInjectionDump::ViewEntry &E : Entries)
    E.Offset = Layout.getShiftedCodePosition(E.Offset);
  Code = std::move(*Laid);
}

/// The line (and, for a reference, the column) in \p Text, formatted by
/// \p R, of each of \p Entries.
void viewLines(StringRef Text, const tooling::Replacements &R,
               ArrayRef<TokenInjectionDump::ViewEntry> Entries,
               std::vector<GeneratedViewLine> &Lines) {
  for (const TokenInjectionDump::ViewEntry &E : Entries) {
    unsigned Offset = R.getShiftedCodePosition(E.Offset);
    bool Reference = E.Kind == TokenInjectionDump::ViewEntry::Reference;
    // A declaration's entry is the start of a line in the unformatted text:
    // the first character that is not a space.
    if (!Reference)
      while (Offset < Text.size() &&
             (Text[Offset] == ' ' || Text[Offset] == '\n'))
        ++Offset;
    StringRef Before = Text.take_front(Offset);
    unsigned Line = 1 + unsigned(Before.count('\n'));
    unsigned Column = Reference ? unsigned(Offset - Before.rfind('\n')) : 0;
    Lines.push_back(
        {Line, Column, E.Key, E.Kind == TokenInjectionDump::ViewEntry::Shown});
  }
}

/// The line map file: "line\tkey" for a declaration the view generated or
/// changed, "line\t~key" for another declaration it shows,
/// "line\tcolumn\t=key" for a reference.
std::string lineMapText(ArrayRef<GeneratedViewLine> Lines) {
  std::string Map;
  for (const GeneratedViewLine &L : Lines) {
    Map += Twine(L.Line).str() + "\t";
    if (L.Column)
      Map += Twine(L.Column).str() + "\t=";
    else if (L.Shown)
      Map += "~";
    Map += L.Key + "\n";
  }
  return Map;
}

/// Writes \p Text to \p Path through a file of its own, renamed into place:
/// the build and clangd may write the same view.
std::error_code writeAtomically(StringRef Path, StringRef Text) {
  SmallString<256> Tmp;
  int FD;
  if (std::error_code EC = llvm::sys::fs::createUniqueFile(
          Path + ".%%%%%%", FD, Tmp, llvm::sys::fs::OF_Text))
    return EC;
  {
    llvm::raw_fd_ostream File(FD, /*shouldClose=*/true);
    File << Text;
  }
  std::error_code EC = llvm::sys::fs::rename(Tmp, Path);
  if (EC)
    llvm::sys::fs::remove(Tmp);
  return EC;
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
  format::FormatStyle Style = viewStyle(SourcePath, Code, FS);
  if (!Style.DisableFormat)
    layOutView(Code, Style, SourcePath, Entries);
  tooling::Replacements R = format::reformat(
      Style, Code, {tooling::Range(0, Code.size())}, SourcePath);
  llvm::Expected<std::string> Formatted =
      tooling::applyAllReplacements(Code, R);
  if (!Formatted) {
    llvm::consumeError(Formatted.takeError());
    R = tooling::Replacements();
    Formatted = Code;
  }
  if (Lines)
    viewLines(*Formatted, R, Entries, *Lines);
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
  StringRef Dir = llvm::sys::path::parent_path(Path);
  std::error_code EC;
  if (!Dir.empty())
    EC = llvm::sys::fs::create_directories(Dir);
  std::string Failed = Path.str();
  if (!EC) {
    auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
    std::string LinesPath = generatedViewLinesPath(Path);
    EC = writeAtomically(Path, View);
    if (!EC && (EC = writeAtomically(LinesPath, lineMapText(Lines))))
      Failed = LinesPath;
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
