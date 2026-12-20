//===--- GeneratedView.cpp - The generated view of a file -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "GeneratedView.h"
#include "FindTarget.h"
#include "ParsedAST.h"
#include "SourceCode.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Frontend/FrontendActions.h"
#include "clang/Frontend/GeneratedView.h"
#include "clang/Lex/Lexer.h"
#include "clang/Tooling/Syntax/Tokens.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"

namespace clang {
namespace clangd {

/// The source directory named in \p BuildDir's CMakeCache.txt; std::nullopt
/// if there is no cache there, an empty string if it names none.
static std::optional<std::string>
cmakeSourceDirectory(llvm::StringRef BuildDir) {
  llvm::SmallString<256> Cache(BuildDir);
  llvm::sys::path::append(Cache, "CMakeCache.txt");
  auto Buf = llvm::MemoryBuffer::getFile(Cache);
  if (!Buf)
    return std::nullopt;
  llvm::StringRef Text = (*Buf)->getBuffer();
  while (!Text.empty()) {
    auto [Line, Rest] = Text.split('\n');
    Text = Rest;
    Line = Line.rtrim("\r");
    if (Line.consume_front("CMAKE_HOME_DIRECTORY:INTERNAL="))
      return Line.str();
  }
  return std::string();
}

/// The path of \p File from the directory \p Source, as CMake's
/// file(RELATIVE_PATH) gives it, with "__" for each "..".
static llvm::SmallString<256> relativeViewPath(llvm::StringRef File,
                                               llvm::StringRef Source) {
  namespace path = llvm::sys::path;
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
  return Rel;
}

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
    std::optional<std::string> Source = cmakeSourceDirectory(Dir);
    if (!Source)
      continue;
    if (Source->empty())
      return std::nullopt;
    llvm::SmallString<256> View(Dir);
    path::append(View, "gcpp", "generated");
    path::append(View, relativeViewPath(File, *Source));
    View += ".gen.cpp";
    return std::string(View);
  }
  return std::nullopt;
}

std::optional<std::string> generatedViewSource(llvm::StringRef ViewPath) {
  namespace path = llvm::sys::path;
  if (!ViewPath.ends_with(".gen.cpp"))
    return std::nullopt;
  // ViewPath is <build>/gcpp/generated/<relative path>.gen.cpp.
  llvm::SmallVector<llvm::StringRef> Rel;
  llvm::StringRef Dir = path::parent_path(ViewPath);
  for (; !Dir.empty() && !(path::filename(Dir) == "generated" &&
                           path::filename(path::parent_path(Dir)) == "gcpp");
       Dir = path::parent_path(Dir))
    Rel.push_back(path::filename(Dir));
  if (Dir.empty())
    return std::nullopt;
  std::optional<std::string> Source =
      cmakeSourceDirectory(path::parent_path(path::parent_path(Dir)));
  if (!Source || Source->empty())
    return std::nullopt;
  llvm::SmallString<256> File(*Source);
  for (llvm::StringRef Component : llvm::reverse(Rel)) {
    if (Component == "__")
      File = path::parent_path(File);
    else
      path::append(File, Component);
  }
  path::append(File, path::filename(ViewPath).drop_back(strlen(".gen.cpp")));
  path::native(File);
  return std::string(File);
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
  if (llvm::sys::fs::status(ViewPath, View) || !llvm::sys::fs::exists(View))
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

namespace {
/// A view's line map (the .lines file beside it).
struct ViewLineMap {
  /// The line (from 1) and view key of each declaration the view shows as
  /// generated or changed: "<line>\t<key>".
  std::vector<std::pair<unsigned, std::string>> Declarations;
  /// The same for the other declarations it shows (members written in a
  /// class): "<line>\t~<key>".
  std::vector<std::pair<unsigned, std::string>> Shown;
  /// Where the name of a reference the view printed starts (line and byte
  /// column, from 1), and the view key of what it refers to:
  /// "<line>\t<column>\t=<key>".
  struct Reference {
    unsigned Line;
    unsigned Column;
    std::string TargetKey;
  };
  std::vector<Reference> References;
};
} // namespace

static ViewLineMap readViewLineMap(llvm::StringRef ViewPath) {
  ViewLineMap Map;
  auto Buf = llvm::MemoryBuffer::getFile(generatedViewLinesPath(ViewPath));
  if (!Buf)
    return Map;
  llvm::StringRef Text = (*Buf)->getBuffer();
  while (!Text.empty()) {
    auto [Line, Rest] = Text.split('\n');
    Text = Rest;
    auto [Number, Entry] = Line.split('\t');
    unsigned N, Column;
    if (Number.getAsInteger(10, N))
      continue;
    auto [ColumnText, Target] = Entry.split('\t');
    if (Target.consume_front("=") && !ColumnText.getAsInteger(10, Column))
      Map.References.push_back({N, Column, Target.str()});
    else if (Entry.consume_front("~"))
      Map.Shown.emplace_back(N, Entry.str());
    else
      Map.Declarations.emplace_back(N, Entry.str());
  }
  return Map;
}

std::optional<unsigned> generatedViewLine(llvm::StringRef ViewPath,
                                          llvm::StringRef MainFile,
                                          const Decl *D) {
  if (generatedViewIsStale(ViewPath, MainFile))
    return std::nullopt;
  std::string Key = TokenInjectionDump::viewKey(D);
  for (const auto &[Line, LineKey] : readViewLineMap(ViewPath).Declarations)
    if (LineKey == Key)
      return Line;
  return std::nullopt;
}

namespace {
/// An identifier of the view: its text and offset.
struct ViewWord {
  llvm::StringRef Text;
  unsigned Offset;
};
} // namespace

/// The identifiers of \p Text, in order.
static std::vector<ViewWord> viewIdentifiers(llvm::StringRef Text,
                                             const LangOptions &LangOpts) {
  std::string Code = Text.str();
  SourceManagerForFile FileSM("view.cpp", Code);
  const SourceManager &SM = FileSM.get();
  std::vector<ViewWord> Words;
  for (const syntax::Token &T :
       syntax::tokenize(SM.getMainFileID(), SM, LangOpts))
    if (T.kind() == tok::identifier) {
      unsigned Offset = SM.getFileOffset(T.location());
      Words.push_back({Text.substr(Offset, T.length()), Offset});
    }
  return Words;
}

/// \p D and, for a template, its pattern and specializations: the
/// declarations a view may show for \p D.
static llvm::SmallVector<const Decl *> withSpecializations(const Decl *D) {
  llvm::SmallVector<const Decl *> Result{D};
  if (const auto *CT = dyn_cast<ClassTemplateDecl>(D)) {
    Result.push_back(CT->getTemplatedDecl());
    llvm::append_range(Result, CT->specializations());
  } else if (const auto *FT = dyn_cast<FunctionTemplateDecl>(D)) {
    Result.push_back(FT->getTemplatedDecl());
    llvm::append_range(Result, FT->specializations());
  }
  return Result;
}

/// Whether the names of declarations in \p D may leave \p D out.
static bool isTransparentScope(const Decl *D) {
  if (isa<LinkageSpecDecl, ExportDecl>(D))
    return true;
  const auto *NS = dyn_cast<NamespaceDecl>(D);
  return NS && (NS->isInline() || NS->isAnonymousNamespace());
}

/// The declaration in \p DC, or in a namespace or class in it, whose view key
/// is \p Key. Only the scopes whose names start the key are searched.
static const Decl *findDeclarationByKey(const DeclContext &DC,
                                        llvm::StringRef Key) {
  for (const Decl *X : DC.decls()) {
    if (isTransparentScope(X)) {
      if (const Decl *Found = findDeclarationByKey(*cast<DeclContext>(X), Key))
        return Found;
      continue;
    }
    const auto *ND = dyn_cast<NamedDecl>(X);
    if (!ND ||
        (ND->getDeclName().isIdentifier() && !Key.contains(ND->getName())))
      continue;
    for (const Decl *C : withSpecializations(X)) {
      std::string CKey = TokenInjectionDump::viewKey(C);
      if (CKey == Key)
        return C;
      if (isa<NamespaceDecl, RecordDecl>(C) && Key.starts_with(CKey + "::"))
        if (const Decl *Found =
                findDeclarationByKey(*cast<DeclContext>(C), Key))
          return Found;
    }
  }
  return nullptr;
}

/// Whether \p R refers to a declaration whose view key is \p Key.
static bool refersToKey(const ReferenceLoc &R, llvm::StringRef Key) {
  return llvm::any_of(R.Targets, [&](const NamedDecl *T) {
    return TokenInjectionDump::viewKey(T) == Key;
  });
}

/// The \p N-th (from 0) reference named \p Name in \p D, in the order the
/// view prints them; with a \p TargetKey, among those that refer to a
/// declaration with that view key only.
static std::optional<ReferenceLoc>
nthReferenceNamed(ParsedAST &AST, const Decl &D, llvm::StringRef Name,
                  unsigned N, llvm::StringRef TargetKey = {}) {
  const SourceManager &SM = AST.getSourceManager();
  std::optional<ReferenceLoc> Found;
  findExplicitReferences(
      &D,
      [&](ReferenceLoc R) {
        if (Found || R.NameLoc.isInvalid())
          return;
        llvm::StringRef Spelled = Lexer::getSourceText(
            CharSourceRange::getTokenRange(SM.getSpellingLoc(R.NameLoc)), SM,
            AST.getLangOpts());
        if (Spelled == Name &&
            (TargetKey.empty() || refersToKey(R, TargetKey)) && N-- == 0)
          Found = std::move(R);
      },
      AST.getHeuristicResolver());
  return Found;
}

/// The declarations of \p Map at or above \p Line (from 1), nearest first.
static std::vector<std::pair<unsigned, std::string>>
declarationsAbove(const ViewLineMap &Map, unsigned Line) {
  std::vector<std::pair<unsigned, std::string>> Keys = Map.Declarations;
  llvm::erase_if(Keys, [&](const auto &Entry) { return Entry.first > Line; });
  llvm::sort(Keys,
             [](const auto &A, const auto &B) { return A.first > B.first; });
  return Keys;
}

/// The view keys \p Map recorded for the names of references, by the offset
/// in \p ViewText where each name starts.
static llvm::DenseMap<size_t, llvm::StringRef>
recordedKeys(const ViewLineMap &Map, llvm::StringRef ViewText) {
  llvm::DenseMap<size_t, llvm::StringRef> Keys;
  for (const ViewLineMap::Reference &R : Map.References) {
    llvm::Expected<size_t> LineStart =
        positionToOffset(ViewText, Position{int(R.Line) - 1, 0});
    if (!LineStart) {
      llvm::consumeError(LineStart.takeError());
      continue;
    }
    Keys[*LineStart + R.Column - 1] = R.TargetKey;
  }
  return Keys;
}

namespace {
/// A declaration the view shows, and the offset of its first line there.
struct ShownDecl {
  const Decl *D;
  size_t Start;
};
} // namespace

/// The declarations of \p Map at or above \p Line (from 1) that \p AST has,
/// nearest first.
static std::vector<ShownDecl> shownAbove(ParsedAST &AST, const ViewLineMap &Map,
                                         llvm::StringRef ViewText,
                                         unsigned Line) {
  std::vector<ShownDecl> Shown;
  for (const auto &[DeclLine, Key] : declarationsAbove(Map, Line)) {
    const Decl *D = findDeclarationByKey(
        *AST.getASTContext().getTranslationUnitDecl(), Key);
    if (!D)
      continue;
    llvm::Expected<size_t> Start =
        positionToOffset(ViewText, Position{int(DeclLine) - 1, 0});
    if (!Start) {
      llvm::consumeError(Start.takeError());
      continue;
    }
    Shown.push_back({D, *Start});
  }
  return Shown;
}

/// The reference that \p Word, of \p Words, is: in the nearest declaration
/// of \p Shown that has a reference with its name at its place, the one with
/// \p Word's name that has as many before it as \p Word has from where the
/// view shows the declaration. With the view key \p Key the view recorded
/// for \p Word, only names that refer to the same are counted: the view and
/// the AST may order two references spelled the same differently (`x.x`).
static std::optional<ReferenceLoc>
countedReference(ParsedAST &AST, llvm::ArrayRef<ShownDecl> Shown,
                 llvm::ArrayRef<ViewWord> Words, const ViewWord &Word,
                 const llvm::DenseMap<size_t, llvm::StringRef> &Keys,
                 llvm::StringRef Key = {}) {
  for (const ShownDecl &S : Shown) {
    unsigned N = llvm::count_if(Words, [&](const ViewWord &W) {
      return W.Offset >= S.Start && W.Offset < Word.Offset &&
             W.Text == Word.Text &&
             (Key.empty() || Keys.lookup(W.Offset) == Key);
    });
    if (std::optional<ReferenceLoc> Ref =
            nthReferenceNamed(AST, *S.D, Word.Text, N, Key))
      return Ref;
  }
  return std::nullopt;
}

/// The declaration whose own name \p Word is, if it is one of the
/// declarations \p Map shows on \p Line (from 1) and \p Word is the first
/// word of \p Words on that line, from \p LineStart, with its name.
static const NamedDecl *declarationNamed(ParsedAST &AST, const ViewLineMap &Map,
                                         llvm::ArrayRef<ViewWord> Words,
                                         const ViewWord &Word, unsigned Line,
                                         size_t LineStart) {
  if (llvm::any_of(Words, [&](const ViewWord &W) {
        return W.Offset >= LineStart && W.Offset < Word.Offset &&
               W.Text == Word.Text;
      }))
    return nullptr;
  for (const auto &Entries : {Map.Declarations, Map.Shown})
    for (const auto &[DeclLine, Key] : Entries) {
      if (DeclLine != Line)
        continue;
      const auto *ND = dyn_cast_or_null<NamedDecl>(findDeclarationByKey(
          *AST.getASTContext().getTranslationUnitDecl(), Key));
      if (ND && ND->getDeclName().isIdentifier() && ND->getName() == Word.Text)
        return ND;
    }
  return nullptr;
}

std::optional<ViewReference> referenceInView(ParsedAST &AST,
                                             llvm::StringRef ViewPath,
                                             llvm::StringRef ViewText,
                                             Position Pos) {
  llvm::Expected<size_t> Offset = positionToOffset(ViewText, Pos);
  if (!Offset) {
    llvm::consumeError(Offset.takeError());
    return std::nullopt;
  }
  std::vector<ViewWord> Words = viewIdentifiers(ViewText, AST.getLangOpts());
  auto Word = llvm::find_if(Words, [&](const ViewWord &W) {
    return W.Offset <= *Offset && *Offset <= W.Offset + W.Text.size();
  });
  if (Word == Words.end())
    return std::nullopt;
  ViewReference Result;
  Result.NameRange = {
      offsetToPosition(ViewText, Word->Offset),
      offsetToPosition(ViewText, Word->Offset + Word->Text.size())};
  ViewLineMap Map = readViewLineMap(ViewPath);
  const SourceManager &SM = AST.getSourceManager();
  // A declaration's own name: the declaration, as there.
  size_t LineStart = *Offset;
  while (LineStart && ViewText[LineStart - 1] != '\n')
    --LineStart;
  if (const NamedDecl *ND =
          declarationNamed(AST, Map, Words, *Word, Pos.line + 1, LineStart)) {
    SourceLocation Loc = ND->getLocation();
    if (Loc.isFileID() && SM.isInMainFile(Loc))
      Result.SourcePos = sourceLocToPosition(SM, Loc);
    Result.Targets.push_back(ND);
    return Result;
  }
  std::vector<ShownDecl> Shown = shownAbove(AST, Map, ViewText, Pos.line + 1);
  llvm::DenseMap<size_t, llvm::StringRef> Keys = recordedKeys(Map, ViewText);
  llvm::StringRef Key = Keys.lookup(Word->Offset);
  std::optional<ReferenceLoc> Counted;
  if (!Key.empty())
    Counted = countedReference(AST, Shown, Words, *Word, Keys, Key);
  // A name the source does not spell (a scope the view writes, a name from a
  // reflection the tokens interpolate): what the view recorded for it.
  if (!Counted && !Key.empty())
    if (const auto *ND = dyn_cast_or_null<NamedDecl>(findDeclarationByKey(
            *AST.getASTContext().getTranslationUnitDecl(), Key))) {
      Result.Targets.push_back(ND);
      return Result;
    }
  if (!Counted)
    Counted = countedReference(AST, Shown, Words, *Word, Keys);
  if (!Counted)
    return std::nullopt;
  if (Counted->NameLoc.isFileID() && SM.isInMainFile(Counted->NameLoc))
    Result.SourcePos = sourceLocToPosition(SM, Counted->NameLoc);
  Result.Targets.assign(Counted->Targets.begin(), Counted->Targets.end());
  return Result;
}

/// The view's modification time.
static llvm::sys::TimePoint<> modificationTime(PathRef View) {
  llvm::sys::fs::file_status Status;
  if (llvm::sys::fs::status(View, Status))
    return {};
  return Status.getLastModificationTime();
}

/// The full AST of \p Inputs' file, with the module files it imports built in
/// \p Modules.
static std::optional<ParsedAST>
buildFullAST(const ParseInputs &Inputs,
             std::unique_ptr<PrerequisiteModules> &Modules) {
  IgnoreDiagnostics IgnoreDiags;
  std::unique_ptr<CompilerInvocation> CI =
      buildCompilerInvocation(Inputs, IgnoreDiags);
  if (!CI)
    return std::nullopt;
  PathRef File = Inputs.CompileCommand.Filename;
  if (Inputs.ModulesManager) {
    Modules =
        Inputs.ModulesManager->buildPrerequisiteModulesFor(File, *Inputs.TFS);
    if (Modules)
      Modules->adjustHeaderSearchOptions(CI->getHeaderSearchOpts());
  }
  return ParsedAST::build(File, Inputs, std::move(CI), {},
                          /*Preamble=*/nullptr);
}

void ViewSourceASTs::withAST(PathRef View, const ParseInputs &Inputs,
                             llvm::function_ref<void(ParsedAST *)> Action) {
  std::lock_guard<std::mutex> Lock(Mutex);
  Entry &E = Entries[View];
  llvm::sys::TimePoint<> ViewTime = modificationTime(View);
  if (!E.AST || E.Contents != Inputs.Contents ||
      E.Command != Inputs.CompileCommand.CommandLine ||
      E.ViewTime != ViewTime) {
    E.AST.reset();
    E.Modules.reset();
    E.Contents = Inputs.Contents;
    E.Command = Inputs.CompileCommand.CommandLine;
    E.ViewTime = ViewTime;
    E.AST = buildFullAST(Inputs, E.Modules);
  }
  Action(E.AST ? &*E.AST : nullptr);
}

void ViewSourceASTs::forget(PathRef View) {
  std::lock_guard<std::mutex> Lock(Mutex);
  Entries.erase(View);
}

} // namespace clangd
} // namespace clang
