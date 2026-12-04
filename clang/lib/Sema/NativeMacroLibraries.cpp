//===--- NativeMacroLibraries.cpp - Native macro libraries ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the native macro libraries of a compilation and the
// test-only builtins that drive them and the native session
// (-fti-test-hooks).
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/NativeMacroLibraries.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/Expr.h"
#include "clang/AST/Mangle.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/FileManager.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/LangOptions.h"
#include "clang/Lex/PPCallbacks.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Lex/PreprocessorOptions.h"
#include "clang/Sema/EffectJournal.h"
#include "clang/Sema/NativeBuildCache.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaNativeMacro.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/IOSandbox.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/VirtualFileSystem.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"

using namespace clang;

NativeMacroLibraries::NativeMacroLibraries(Preprocessor &PP) : PP(PP) {}

NativeMacroLibraries::~NativeMacroLibraries() = default;

NativeBuildCache &NativeMacroLibraries::buildCache() {
  if (!BuildCache)
    BuildCache = std::make_unique<NativeBuildCache>(
        PP.getDiagnostics(),
        NativeBuildCache::settingsFor(PP.getPreprocessorOpts()));
  return *BuildCache;
}

SmallVector<std::string, 2>
NativeMacroLibraries::hostFileNames(StringRef Name) {
  llvm::Triple Host(llvm::sys::getProcessTriple());
  if (Host.isOSWindows())
    return {(Name + ".dll").str(), ("lib" + Name + ".dll").str()};
  if (Host.isOSDarwin())
    return {("lib" + Name + ".dylib").str()};
  return {("lib" + Name + ".so").str()};
}

bool NativeMacroLibraries::isValidName(StringRef Name) {
  return !Name.empty() && Name.find_first_of("/\\") == StringRef::npos;
}

bool NativeMacroLibraries::isPath(StringRef Name) {
  return llvm::sys::path::is_absolute(Name) ||
         llvm::any_of(Name,
                      [](char C) { return llvm::sys::path::is_separator(C); });
}

bool NativeMacroLibraries::load(StringRef Path, SourceLocation Loc,
                                StringRef ModuleName) {
  // The real path identifies the file, and it is absolute, which
  // LF_SearchLibraryDir needs on Windows. Files are looked at through the
  // compilation's file system (the IO sandbox of -cc1 refuses direct access).
  SmallString<256> Real;
  if (PP.getFileManager().getVirtualFileSystem().getRealPath(Path, Real))
    Real = Path;
  auto [It, Inserted] = LoadedFiles.try_emplace(Real, false);
  if (!Inserted)
    return It->second;

  using llvm::sys::DynamicLibrary;
  std::string Err;
  // Loading code into the compiler's process cannot go through the virtual
  // file system: the one place that bypasses the IO sandbox.
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  DynamicLibrary Lib = DynamicLibrary::getPermanentLibrary(
      Real.c_str(), &Err,
      DynamicLibrary::LF_Now | DynamicLibrary::LF_Local |
          DynamicLibrary::LF_SearchLibraryDir);
  if (!Lib.isValid()) {
    PP.Diag(Loc, diag::err_native_library_load) << Err;
    if (!ModuleName.empty())
      PP.Diag(Loc, diag::note_native_library_required_by) << ModuleName;
    return false;
  }
  Libraries.push_back({std::string(Path), Lib});
  It->second = true;
  if (PPCallbacks *CB = PP.getPPCallbacks())
    CB->ExternalFileDependency(Path);
  return true;
}

bool NativeMacroLibraries::loadCommandLineLibraries(SourceLocation Loc) {
  if (CommandLine != CommandLineState::NotLoaded)
    return CommandLine == CommandLineState::Loaded;
  bool Ok = true;
  for (const std::string &Path : PP.getLangOpts().NativeMacroLibs)
    Ok &= load(Path, Loc);
  // The library of -fnative-source=, built now or found in the cache.
  const PreprocessorOptions &PPOpts = PP.getPreprocessorOpts();
  if (!PPOpts.NativeSources.empty()) {
    SourceLibrary = buildCache().buildSourceLibrary(
        Loc, PPOpts.NativeSources, llvm::join(PPOpts.NativeSourceOptions, " "));
    SourceLibraryFailed =
        SourceLibrary.empty() || !loadBuiltLibrary(SourceLibrary, Loc);
    Ok &= !SourceLibraryFailed;
  }
  CommandLine = Ok ? CommandLineState::Loaded : CommandLineState::Failed;
  return Ok;
}

bool NativeMacroLibraries::requireLibrary(StringRef Name, SourceLocation Loc,
                                          ArrayRef<std::string> ExtraDirs,
                                          StringRef ModuleName,
                                          std::string *File) {
  using namespace llvm::sys;
  // A path names the file; a name is mapped to the host's file names. A path
  // is not cached here: the same relative path means different files in
  // different directories, and load() opens each file once.
  bool IsPath = isPath(Name);
  bool IsAbsolute = IsPath && path::is_absolute(Name);
  if (!IsPath && !isValidName(Name)) {
    PP.Diag(Loc, diag::err_native_library_bad_name)
        << Name << hostFileNames("mymacros").front();
    return false;
  }
  bool *Cached = nullptr;
  if (!IsPath) {
    auto [It, Inserted] = RequiredNames.try_emplace(Name, false);
    if (!Inserted)
      return It->second;
    Cached = &It->second;
  }

  SmallVector<std::string, 2> Files;
  if (IsPath)
    Files.push_back(Name.str());
  else
    Files = hostFileNames(Name);

  // The directories, like #include "...": for a relative path first the
  // directory of the file containing Loc. An absolute path searches none.
  SmallVector<std::string, 8> Dirs;
  if (IsPath && !IsAbsolute && Loc.isValid()) {
    SourceManager &SM = PP.getSourceManager();
    if (OptionalFileEntryRef F =
            SM.getFileEntryRefForID(SM.getFileID(SM.getExpansionLoc(Loc)))) {
      StringRef Dir = path::parent_path(F->getName());
      Dirs.push_back(Dir.empty() ? "." : Dir.str());
    }
  }
  if (!IsAbsolute) {
    for (const std::string &D : PP.getPreprocessorOpts().NativeMacroPaths)
      Dirs.push_back(D);
    for (const std::string &D : ExtraDirs)
      Dirs.push_back(D.empty() ? "." : D);
  }

  llvm::vfs::FileSystem &FS = PP.getFileManager().getVirtualFileSystem();
  auto Found = [&](StringRef Path) {
    bool Ok = load(Path, Loc, ModuleName);
    if (Cached)
      *Cached = Ok;
    if (Ok && File) {
      SmallString<256> Abs(Path);
      FS.makeAbsolute(Abs);
      path::remove_dots(Abs, /*remove_dot_dot=*/true);
      *File = std::string(Abs);
    }
    return Ok;
  };
  if (IsAbsolute) {
    if (FS.exists(Name))
      return Found(Name);
  } else {
    for (StringRef Dir : Dirs)
      for (const std::string &F : Files) {
        SmallString<256> Path(Dir);
        path::append(Path, F);
        path::native(Path);
        if (FS.exists(Path))
          return Found(Path);
      }
  }

  if (!ModuleName.empty())
    PP.Diag(Loc, diag::err_native_library_module_not_found)
        << ModuleName << Name << Files.front() << IsPath;
  else
    PP.Diag(Loc, diag::err_native_library_not_found)
        << Name << Files.front() << IsPath;
  if (Dirs.empty() && !IsAbsolute)
    PP.Diag(Loc, diag::note_native_library_no_dirs);
  else if (!Dirs.empty())
    PP.Diag(Loc, diag::note_native_library_searched) << llvm::join(Dirs, ", ");
  return false;
}

bool NativeMacroLibraries::requireForTU(StringRef Name, SourceLocation Loc) {
  std::string File;
  if (!requireLibrary(Name, Loc, {}, {}, &File))
    return false;
  // A path is recorded as the file found, so that an importer loads the same
  // file wherever it is.
  std::string Required = isPath(Name) ? File : Name.str();
  if (!llvm::is_contained(RequiredByTU, Required))
    RequiredByTU.push_back(std::move(Required));
  return true;
}

void *NativeMacroLibraries::lookup(StringRef Symbol) const {
  std::string S(Symbol);
  for (const Library &L : Libraries) {
    llvm::sys::DynamicLibrary Handle = L.Handle;
    if (void *P = Handle.getAddressOfSymbol(S.c_str()))
      return P;
  }
  return nullptr;
}

bool NativeMacroLibraries::callsEnabled() const {
  return PP.getLangOpts().NativeCall || !Libraries.empty();
}

std::string NativeMacroLibraries::symbolName(ASTContext &Ctx,
                                             const FunctionDecl *FD) {
  if (FD->isExternC())
    return FD->getName().str();
  std::unique_ptr<MangleContext> MC(Ctx.createMangleContext());
  std::string S;
  llvm::raw_string_ostream OS(S);
  MC->mangleName(GlobalDecl(FD), OS);
  return S;
}

/// The -fnative-macro-lib= paths, separated by commas.
static std::string commandLineLibraries(const LangOptions &Opts) {
  return llvm::join(Opts.NativeMacroLibs, ", ");
}

/// The -fnative-source= files, separated by commas.
static std::string nativeSources(const PreprocessorOptions &Opts) {
  return llvm::join(Opts.NativeSources, ", ");
}

/// The qualified name whose native consteval entry \p Sym is (<gtl/native.h>:
/// gtl_consteval__ and the parts of the qualified name joined with __), or
/// "" if it is not one.
static std::string constevalEntryName(StringRef Sym) {
  std::string QName;
  if (!Sym.consume_front("gtl_consteval__"))
    return QName;
  for (size_t I = 0; I != Sym.size(); ++I) {
    if (Sym[I] == '_' && I + 1 != Sym.size() && Sym[I + 1] == '_') {
      QName += "::";
      ++I;
    } else
      QName += Sym[I];
  }
  return QName;
}

void *NativeMacroLibraries::findFunction(ASTContext &Ctx,
                                         const FunctionDecl *FD,
                                         StringRef Caller,
                                         SourceLocation Loc) {
  // As GCC: a library that cannot be loaded is an error, and the others are
  // searched all the same.
  (void)loadCommandLineLibraries(Loc);
  // A failed build of the -fnative-source= library is reported once, where
  // it was built (as GCC).
  if (SourceLibraryFailed)
    return nullptr;
  std::string Sym = symbolName(Ctx, FD);
  if (void *P = lookup(Sym))
    return P;
  bool CommandLine = !PP.getLangOpts().NativeMacroLibs.empty();
  bool Source = !SourceLibrary.empty();
  if (Libraries.empty() && !CommandLine)
    PP.Diag(Loc, diag::err_native_no_library) << Caller;
  else
    PP.Diag(Loc, diag::err_native_symbol_not_found)
        << Caller << FD << Sym << (Source ? 2 + CommandLine : CommandLine)
        << commandLineLibraries(PP.getLangOpts())
        << nativeSources(PP.getPreprocessorOpts());
  return nullptr;
}

NativeCallResult NativeMacroLibraries::call(ASTContext &Ctx,
                                            const FunctionDecl *FD,
                                            NativeInterface I,
                                            const TokenSequence *Args,
                                            StringRef Text,
                                            SourceLocation Loc,
                                            NativeReflectionQueries *Queries) {
  NativeCallResult Out;
  // A native consteval function (<gtl/native_eval>) without an
  // implementation in the loaded libraries: an exception, reported where the
  // function is called (as GCC).
  (void)loadCommandLineLibraries(Loc);
  if (SourceLibraryFailed)
    return Out;
  std::string Sym = symbolName(Ctx, FD);
  std::string QName = constevalEntryName(Sym);
  if (!QName.empty() && !Libraries.empty() && !lookup(Sym)) {
    const LangOptions &Opts = PP.getLangOpts();
    std::string Where =
        Opts.NativeMacroLibs.empty()
            ? std::string("the native macro libraries required by "
                          "std::meta::require_native_library or imported "
                          "modules")
            : "the libraries given with -fnative-macro-lib= (" +
                  commandLineLibraries(Opts) + ")";
    if (!SourceLibrary.empty())
      Where = "the library built from -fnative-source= (" +
              nativeSources(PP.getPreprocessorOpts()) + ")" +
              (Opts.NativeMacroLibs.empty() ? std::string()
                                            : " or " + Where);
    Out.K = NativeCallResult::Failure;
    Out.String =
        QName + ": no native implementation: its entry " + Sym +
        " is not defined in " + Where +
        "; define it with @native_consteval_implementation or TIN_CONSTEVAL";
    return Out;
  }
  void *P = findFunction(Ctx, FD, "'native_call'", Loc);
  if (!P)
    return Out;

  if (I == NativeInterface::Text) {
    // std::meta::native_result and tin_result have this layout; called
    // through the real function type, so that the host compiler applies the
    // C ABI. The text is copied at once (the library owns it).
    struct Result {
      bool Ok;
      const char *Text;
    };
    std::string In = Text.str();
    Result R = reinterpret_cast<Result (*)(const char *)>(P)(In.c_str());
    if (!R.Ok) {
      Out.K = NativeCallResult::Failure;
      Out.String = R.Text ? R.Text : "the native function reported a failure";
      return Out;
    }
    Out.K = NativeCallResult::Text;
    Out.String = R.Text ? R.Text : "";
    return Out;
  }

  NativeMacroSession Session(PP, Ctx, Loc);
  Session.setQueries(Queries);
  const TokenSequence *Result = nullptr;
  std::string Message;
  switch (Session.callStructured(P, Args, Result, Message)) {
  case NativeMacroSession::Outcome::Success:
    Out.K = NativeCallResult::Tokens;
    Out.Seq = Result;
    break;
  case NativeMacroSession::Outcome::Failure:
    Out.K = NativeCallResult::Failure;
    Out.String = std::move(Message);
    break;
  case NativeMacroSession::Outcome::InvalidHandle:
    PP.Diag(Loc, diag::err_native_call_invalid_handle) << FD << Message;
    break;
  case NativeMacroSession::Outcome::BadResult:
    PP.Diag(Loc, diag::err_native_call_bad_result) << FD << Message;
    break;
  }
  return Out;
}

//===----------------------------------------------------------------------===//
// TokenInjectionSema: std::meta::native_call and require_native_library.
//===----------------------------------------------------------------------===//

bool sema::EffectJournal::nativeCallsEnabled() {
  return S.TokenInjection().nativeLibraries().callsEnabled();
}

NativeCallResult sema::EffectJournal::nativeCall(const FunctionDecl *Fn,
                                                 NativeInterface I,
                                                 const TokenSequence *Args,
                                                 StringRef Text,
                                                 SourceLocation Loc,
                                                 NativeReflectionQueries &Queries) {
  return S.TokenInjection().nativeLibraries().call(S.Context, Fn, I, Args,
                                                   Text, Loc, &Queries);
}

bool sema::EffectJournal::requireNativeLibrary(StringRef Name,
                                               SourceLocation Loc) {
  return S.TokenInjection().nativeLibraries().requireForTU(Name, Loc);
}

//===----------------------------------------------------------------------===//
// SemaTokenInjection: the libraries and their test-only builtins.
//===----------------------------------------------------------------------===//

NativeMacroLibraries &SemaTokenInjection::nativeLibraries() {
  if (!NativeLibs)
    NativeLibs = std::make_unique<NativeMacroLibraries>(SemaRef.PP);
  return *NativeLibs;
}

static StringLiteral *stringArg(CallExpr *Call, unsigned I) {
  return dyn_cast<StringLiteral>(Call->getArg(I)->IgnoreParenImpCasts());
}

ExprResult SemaTokenInjection::CheckNativeTestBuiltinCall(unsigned BuiltinID,
                                                          CallExpr *Call) {
  ASTContext &Ctx = getASTContext();
  SourceLocation Loc = Call->getBeginLoc();

  // int __builtin_ti_test_native_require("name"): requireForTU now; 1.
  if (BuiltinID == Builtin::BI__builtin_ti_test_native_require) {
    if (SemaRef.checkArgCount(Call, 1))
      return ExprError();
    StringLiteral *Name = stringArg(Call, 0);
    if (!Name) {
      Diag(Loc, diag::err_ti_test_hook_failed)
          << "native_require expects a string literal";
      return ExprError();
    }
    if (!nativeLibraries().requireForTU(Name->getString(), Loc))
      return ExprError();
    return IntegerLiteral::Create(
        Ctx, llvm::APInt(Ctx.getIntWidth(Ctx.IntTy), 1), Ctx.IntTy, Loc);
  }

  // The calls: (fn, "text").
  bool IsSeq = BuiltinID == Builtin::BI__builtin_ti_test_native_call_seq;
  StringRef Name = IsSeq ? "native_call_seq" : "native_call_text";
  if (SemaRef.checkArgCount(Call, 2))
    return ExprError();
  auto *DRE = dyn_cast<DeclRefExpr>(Call->getArg(0)->IgnoreParenImpCasts());
  auto *FD = DRE ? dyn_cast<FunctionDecl>(DRE->getDecl()) : nullptr;
  StringLiteral *Arg = stringArg(Call, 1);
  if (!FD || !Arg) {
    Diag(Loc, diag::err_ti_test_hook_failed)
        << (Name + " expects a function and a string literal").str();
    return ExprError();
  }
  NativeInterface Want =
      IsSeq ? NativeInterface::Structured : NativeInterface::Text;
  if (getNativeInterface(FD) != Want) {
    Diag(Loc, diag::err_ti_test_hook_failed)
        << ("'" + FD->getName() + "' does not have the signature '" +
            (IsSeq ? "tin_result(const tin_api *, tin_seq, tin_seq *)"
                   : "std::meta::native_result(const char *)") +
            "'")
               .str();
    return ExprError();
  }
  void *P = nativeLibraries().findFunction(
      Ctx, FD, ("'__builtin_ti_test_" + Name + "'").str(), Loc);
  if (!P)
    return ExprError();

  std::string Out;
  if (IsSeq) {
    // const char *__builtin_ti_test_native_call_seq(fn, "tokens"): fn gets the
    // tokens of the literal, lexed where they are written (so that they have
    // source locations, as the tokens of ^^{ } have); the tokens it returns,
    // printed.
    SmallVector<Token, 16> Toks;
    if (!lexTestTokens(Arg, Loc, Toks))
      return ExprError();
    NativeMacroSession Session(SemaRef.PP, Ctx, Loc);
    const TokenSequence *Result = nullptr;
    std::string Message;
    switch (Session.callStructured(P, TokenSequence::create(Ctx, Toks), Result,
                                   Message)) {
    case NativeMacroSession::Outcome::Success:
      break;
    case NativeMacroSession::Outcome::Failure:
      Diag(Loc, diag::err_ti_test_hook_failed)
          << ("the native function failed: " + Message);
      return ExprError();
    case NativeMacroSession::Outcome::InvalidHandle:
      Diag(Loc, diag::err_native_call_invalid_handle) << FD << Message;
      return ExprError();
    case NativeMacroSession::Outcome::BadResult:
      Diag(Loc, diag::err_native_call_bad_result) << FD << Message;
      return ExprError();
    }
    llvm::raw_string_ostream OS(Out);
    Result->print(OS);
  } else {
    // const char *__builtin_ti_test_native_call_text(fn, "argument"): the text
    // fn returns. std::meta::native_result and tin_result have this layout;
    // called through the real function type, so that the host compiler
    // applies the C ABI.
    struct Result {
      bool Ok;
      const char *Text;
    };
    std::string In = Arg->getString().str();
    Result R = reinterpret_cast<Result (*)(const char *)>(P)(In.c_str());
    if (!R.Ok) {
      Diag(Loc, diag::err_ti_test_hook_failed)
          << ("the native function failed: " +
              std::string(R.Text ? R.Text : "(no message)"));
      return ExprError();
    }
    if (R.Text)
      Out = R.Text;
  }
  QualType StrTy = Ctx.getStringLiteralArrayType(Ctx.CharTy, Out.size());
  Expr *SL = StringLiteral::Create(Ctx, Out, StringLiteralKind::Ordinary,
                                   /*Pascal=*/false, StrTy, Loc);
  return SemaRef.DefaultFunctionArrayConversion(SL);
}
