//===--- NativeBuildCache.cpp - Native code built from source -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the cache of native objects and libraries built from
// source (layout, keys, manifest lines and locks: NativeBuildCache.h).
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/NativeBuildCache.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/Version.h"
#include "clang/Lex/PreprocessorOptions.h"
#include "clang/Options/OptionUtils.h"
#include "clang/Options/Options.h"
#include "clang/Sema/NativeHost.h"
#include "clang/Sema/NativeUnitBuilder.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Object/COFF.h"
#include "llvm/Object/COFFImportFile.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/OptTable.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/IOSandbox.h"
#include "llvm/Support/LockFileManager.h"
#include "llvm/Support/MD5.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/ThreadPool.h"
#include "llvm/Support/Threading.h"
#include "llvm/Support/TimeProfiler.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"
#include <algorithm>
#include <chrono>
#include <thread>

using namespace clang;

LLVM_INSTANTIATE_REGISTRY_EX(CLANG_ABI_EXPORT, NativeUnitBuilderRegistry)

NativeUnitBuilder::~NativeUnitBuilder() = default;

namespace {

/// md5 of a series of pieces, each followed by a NUL byte, as 32 lowercase
/// hex digits (the key format of the cache).
class Hasher {
  llvm::MD5 Hash;

public:
  void add(StringRef S) {
    Hash.update(S);
    const uint8_t Sep = 0;
    Hash.update(llvm::ArrayRef<uint8_t>(Sep));
  }
  std::string hex() {
    llvm::MD5::MD5Result R;
    Hash.final(R);
    return std::string(R.digest());
  }
};

/// A file of another compiler older than this is left behind by a compiler
/// that died; no lock is waited for longer.
constexpr std::chrono::seconds StaleAfter(600);

/// Removes the files of <cache>/tmp that a compiler that died left behind.
void sweepTmp(StringRef Tmp) {
  std::error_code EC;
  auto Now = std::chrono::system_clock::now();
  for (llvm::sys::fs::directory_iterator It(Tmp, EC), End; !EC && It != End;
       It.increment(EC)) {
    llvm::sys::fs::file_status St;
    if (!llvm::sys::fs::status(It->path(), St) &&
        Now - St.getLastModificationTime() >= StaleAfter)
      llvm::sys::fs::remove(It->path());
  }
}

bool isWindowsHost() {
  return llvm::Triple(llvm::sys::getProcessTriple()).isOSWindows();
}

const char *librarySuffix() { return isWindowsHost() ? ".dll" : ".so"; }

std::string join(StringRef Dir, StringRef A, StringRef B = "") {
  SmallString<256> P(Dir);
  llvm::sys::path::append(P, A, B);
  return std::string(P);
}

bool readFile(StringRef Path, std::string &Out) {
  auto Buf = llvm::MemoryBuffer::getFile(Path, /*IsText=*/false,
                                         /*RequiresNullTerminator=*/false);
  if (!Buf)
    return false;
  Out = (*Buf)->getBuffer().str();
  return true;
}

/// The words of an option string: white space separates, '...' and "..."
/// group.
std::vector<std::string> splitOptions(StringRef Options) {
  std::vector<std::string> Out;
  std::string Cur;
  bool Have = false;
  char Quote = 0;
  for (char C : Options) {
    if (Quote) {
      if (C == Quote)
        Quote = 0;
      else
        Cur += C;
    } else if (C == '\'' || C == '"') {
      Quote = C;
      Have = true;
    } else if (C == ' ' || C == '\t' || C == '\n') {
      if (Have)
        Out.push_back(Cur);
      Cur.clear();
      Have = false;
    } else {
      Cur += C;
      Have = true;
    }
  }
  if (Have)
    Out.push_back(Cur);
  return Out;
}

/// An option list in a key: each word followed by '\n'.
std::string keyText(ArrayRef<std::string> Words) {
  std::string S;
  for (const std::string &W : Words)
    S += W + '\n';
  return S;
}

/// The prerequisites of a make-style depfile after the first (the source),
/// but \p Input (the source too: with a precompiled header, the header it
/// was made from comes first).
std::vector<std::string> readDepfile(StringRef Path, StringRef Input = "") {
  std::vector<std::string> Out;
  std::string D;
  if (!readFile(Path, D))
    return Out;
  size_t Colon = D.find(": ");
  if (Colon == std::string::npos)
    return Out;
  std::string Cur;
  bool First = true;
  auto Flush = [&] {
    if (!Cur.empty()) {
      if (!First)
        Out.push_back(Cur);
      First = false;
    }
    Cur.clear();
  };
  for (size_t I = Colon + 2; I < D.size(); ++I) {
    char C = D[I];
    char N = I + 1 < D.size() ? D[I + 1] : 0;
    if (C == '\\' && (N == '\n' || N == '\r')) {
      // A line continuation.
      while (I + 1 < D.size() && (D[I + 1] == '\n' || D[I + 1] == '\r'))
        ++I;
      Flush();
    } else if (C == '\\' && (N == ' ' || N == '#')) {
      Cur += N;
      ++I;
    } else if (C == '$' && N == '$') {
      Cur += '$';
      ++I;
    } else if (C == ' ' || C == '\n' || C == '\t' || C == '\r') {
      Flush();
    } else {
      Cur += C;
    }
  }
  Flush();
  if (!Input.empty())
    llvm::erase(Out, Input);
  return Out;
}

/// A lock of the cache, \p Path ".lock" (llvm::LockFileManager: the file
/// names its owner, and a lock whose owner died is taken over at once);
/// released when destroyed.
using CacheLock = std::unique_ptr<llvm::LockFileManager>;

/// Take the lock \p Path; null if another compiler holds it, or if it cannot
/// be taken (\p Error: a cache on a read-only or link-less file system).
/// Without the lock the caller builds anyway, as clang's module cache does:
/// what it builds moves into place whole (moveIntoPlace), and an error of
/// the cache itself is then reported when it is written.
CacheLock tryLock(StringRef Path, bool &Error) {
  Error = false;
  auto L = std::make_unique<llvm::LockFileManager>(Path);
  llvm::Expected<bool> Got = L->tryLock();
  if (!Got) {
    llvm::consumeError(Got.takeError());
    Error = true;
    return nullptr;
  }
  return *Got ? std::move(L) : nullptr;
}

/// What lockOrWait found.
enum class Waited {
  /// Build here: under the lock returned, or without one if it cannot be
  /// taken (tryLock).
  Mine,
  /// The result another compiler built is in the cache.
  Done,
  /// One compiler held the lock for StaleAfter.
  TimedOut,
};

/// Take the lock \p Path, or wait until \p Done: the result another compiler
/// builds under the lock is in the cache. Another compiler may take the lock
/// first when it is released (its holder built nothing), so this waits for
/// as many holders as come, one after the other.
CacheLock lockOrWait(StringRef Path, llvm::function_ref<bool()> Done,
                     Waited &W) {
  W = Waited::Done;
  while (!Done()) {
    auto L = std::make_unique<llvm::LockFileManager>(Path);
    llvm::Expected<bool> Got = L->tryLock();
    if (!Got) {
      llvm::consumeError(Got.takeError());
      W = Waited::Mine;
      return nullptr;
    }
    if (*Got) {
      if (Done())
        return nullptr;
      W = Waited::Mine;
      return L;
    }
    if (L->waitForUnlockFor(StaleAfter) == llvm::WaitForUnlockResult::Timeout) {
      W = Waited::TimedOut;
      return nullptr;
    }
  }
  return nullptr;
}

/// Move \p From to \p To, which may exist already (another compiler built
/// the same content).
bool moveIntoPlace(StringRef From, StringRef To) {
  if (!llvm::sys::fs::rename(From, To))
    return true;
  bool There = llvm::sys::fs::exists(To);
  llvm::sys::fs::remove(From);
  return There;
}

std::string commandText(ArrayRef<std::string> Args) {
  return llvm::join(Args, " ");
}

enum VerboseWhat { FoundInCache, Compiling, Linking, BuiltByOther };

constexpr const char *NoBuilder =
    "this program does not include the native builder (clangNativeBuild)";

} // namespace

/// The default cache directory: gcpp-native in %LOCALAPPDATA% on Windows,
/// else in $XDG_CACHE_HOME or ~/.cache; in the current directory without
/// them.
static std::string defaultCacheDir() {
  std::optional<std::string> Base;
  if (isWindowsHost()) {
    Base = llvm::sys::Process::GetEnv("LOCALAPPDATA");
  } else {
    Base = llvm::sys::Process::GetEnv("XDG_CACHE_HOME");
    if (!Base || Base->empty())
      if (std::optional<std::string> Home = llvm::sys::Process::GetEnv("HOME"))
        Base = *Home + "/.cache";
  }
  SmallString<256> R(Base && !Base->empty() ? *Base : std::string("."));
  llvm::sys::path::append(R, "gcpp-native");
  return std::string(R);
}

/// clang in the directory \p Dir.
static std::string clangIn(StringRef Dir) {
  SmallString<256> P(Dir);
  llvm::sys::path::append(P, "clang");
#ifdef _WIN32
  P += ".exe";
#endif
  return std::string(P);
}

/// The driver: this compiler's own executable (the -cc1 tool is the driver
/// binary), never a compiler found on PATH. A tool that is not a clang
/// driver (clangd) uses the clang next to it; a program that embeds the
/// compiler as a library (libclang) and has none, the clang next to that
/// library or in the bin directory beside it.
static std::string findDriver() {
  static int Anchor;
  std::string Driver = llvm::sys::fs::getMainExecutable("clang", &Anchor);
  StringRef Stem = llvm::sys::path::stem(Driver);
  if (Driver.empty() || Stem.starts_with_insensitive("clang-cl") ||
      (Stem.starts_with_insensitive("clang") &&
       (Stem.size() == 5 || Stem[5] == '+' || Stem[5] == '-')))
    return Driver;
  Driver = clangIn(llvm::sys::path::parent_path(Driver));
  std::string Lib = native_host::compilerModulePath();
  if (llvm::sys::fs::is_regular_file(Driver) || Lib.empty())
    return Driver;
  StringRef LibDir = llvm::sys::path::parent_path(Lib);
  for (std::string C :
       {clangIn(LibDir),
        clangIn((llvm::sys::path::parent_path(LibDir) + "/bin").str())})
    if (llvm::sys::fs::is_regular_file(C))
      return C;
  return Driver;
}

NativeBuildCache::NativeBuildCache(DiagnosticsEngine &Diags, Settings Set)
    : Diags(Diags), S(std::move(Set)) {
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  // The cache root, absolute (the library is loaded by its path).
  SmallString<256> R(S.CacheDir.empty() ? defaultCacheDir() : S.CacheDir);
  makeAbsolute(R);
  llvm::sys::path::native(R);
  Root = std::string(R);
  Driver = findDriver();
  // The compiler identity: its version and its binary (path, size, time), so
  // that a rebuilt compiler does not reuse old objects. The driver and the
  // compiler are one binary here.
  Identity = getClangFullVersion();
  llvm::sys::fs::file_status St;
  if (!Driver.empty() && !llvm::sys::fs::status(Driver, St))
    Identity +=
        "|" + Driver + ":" + std::to_string(St.getSize()) + ":" +
        std::to_string(llvm::sys::toTimeT(St.getLastModificationTime()));
  auto Builders = NativeUnitBuilderRegistry::entries();
  if (Builders.begin() != Builders.end())
    Builder = Builders.begin()->instantiate();
}

NativeBuildCache::~NativeBuildCache() { finishPrepare(); }

void NativeBuildCache::makeAbsolute(SmallVectorImpl<char> &P) const {
  if (S.WorkingDir.empty())
    llvm::sys::fs::make_absolute(P);
  else
    llvm::sys::path::make_absolute(S.WorkingDir, P);
}

NativeBuildCache::Settings
NativeBuildCache::settingsFor(const PreprocessorOptions &PPOpts) {
  Settings Set;
  Set.CacheDir = PPOpts.NativeCacheDir;
  return Set;
}

std::string NativeBuildCache::contentHash(StringRef Path) {
  auto [It, Inserted] = ContentHashes.try_emplace(Path);
  if (Inserted) {
    std::string C;
    if (readFile(Path, C)) {
      Hasher H;
      H.add(C);
      It->second = H.hex();
    }
  }
  return It->second;
}

bool NativeBuildCache::lookupObject(StringRef SourceKey, Object &Out,
                                    StringRef Ext) {
  std::string M;
  if (!readFile(join(Root, "manifest", SourceKey), M))
    return false;
  SmallVector<StringRef, 16> Lines;
  StringRef(M).split(Lines, '\n', /*MaxSplit=*/-1, /*KeepEmpty=*/false);
  for (StringRef Line : Lines) {
    SmallVector<StringRef, 16> F;
    Line.split(F, '\t');
    if (F.empty() || F[0].size() != 32 || F.size() % 2 != 1)
      continue;
    std::string Path = join(Root, "obj", (F[0] + Ext).str());
    bool Ok = llvm::sys::fs::exists(Path);
    for (size_t I = 1; Ok && I + 1 < F.size(); I += 2)
      Ok = contentHash(F[I]) == F[I + 1];
    if (!Ok)
      continue;
    Out.Key = F[0].str();
    Out.Path = Path;
    std::string Pcm = join(Root, "obj", (F[0] + ".pcm").str());
    Out.ModuleFile = llvm::sys::fs::exists(Pcm) ? Pcm : "";
    Out.Headers.clear();
    Hasher Set;
    for (size_t I = 1; I + 1 < F.size(); I += 2) {
      Out.Headers.emplace_back(F[I].str(), F[I + 1].str());
      Set.add(F[I]);
      Set.add(F[I + 1]);
    }
    Out.HeaderSetHash = Set.hex();
    return true;
  }
  return false;
}

std::string NativeBuildCache::recordObject(StringRef SourceKey,
                                           ArrayRef<std::string> Deps,
                                           Object &Out) {
  Hasher Key, Set;
  Key.add(SourceKey);
  std::string Line;
  Out.Headers.clear();
  for (const std::string &D : Deps) {
    std::string C = contentHash(D);
    Key.add(D);
    Key.add(C);
    Set.add(D);
    Set.add(C);
    Line += '\t' + D + '\t' + C;
    Out.Headers.emplace_back(D, C);
  }
  Out.Key = Key.hex();
  Out.HeaderSetHash = Set.hex();
  Line = Out.Key + Line + '\n';
  int FD;
  if (!llvm::sys::fs::openFileForWrite(join(Root, "manifest", SourceKey), FD,
                                       llvm::sys::fs::CD_OpenAlways,
                                       llvm::sys::fs::OF_Append)) {
    // One unbuffered write: lines of concurrent compilers do not interleave.
    llvm::raw_fd_ostream OS(FD, /*shouldClose=*/true, /*unbuffered=*/true);
    OS << Line;
  }
  return Out.Key;
}

/// The module files \p Options give (-fmodule-file=[<name>=]<file>): inputs
/// of a compile that its depfile does not list.
static std::vector<std::string> moduleFilesOf(ArrayRef<std::string> Options) {
  std::vector<std::string> Out;
  forEachOption(Options, llvm::opt::Visibility(options::ClangOption),
                [&](const llvm::opt::Arg &A, ArrayRef<std::string>) {
                  if (A.getOption().matches(options::OPT_fmodule_file))
                    Out.push_back(
                        splitModuleFileValue(A.getValue()).second.str());
                });
  return Out;
}

void NativeBuildCache::recordFailure(StringRef SourceKey,
                                     ArrayRef<std::string> Deps,
                                     const Failure &F) {
  // The inputs, each a tab and its path, a tab and its content hash; the
  // error line; then the output.
  std::string Text;
  for (const std::string &D : Deps)
    Text += '\t' + D + '\t' + contentHash(D);
  Text += '\n' + std::to_string(F.ErrorLine) + '\n';
  Text += F.Output;
  std::string Tmp =
      join(Root, "tmp",
           SourceKey.str() + ".failed." +
               std::to_string(llvm::sys::Process::getProcessId()));
  {
    std::error_code EC;
    llvm::raw_fd_ostream OS(Tmp, EC, llvm::sys::fs::OF_None);
    if (EC)
      return;
    OS << Text;
  }
  if (!moveIntoPlace(Tmp, join(Root, "failed", SourceKey)))
    llvm::sys::fs::remove(Tmp);
}

bool NativeBuildCache::lookupFailure(StringRef SourceKey, Failure &Out) {
  std::string F;
  if (!readFile(join(Root, "failed", SourceKey), F))
    return false;
  auto [Deps, Rest] = StringRef(F).split('\n');
  auto [Line, Output] = Rest.split('\n');
  SmallVector<StringRef, 16> D;
  if (!Deps.empty())
    Deps.drop_front().split(D, '\t', /*MaxSplit=*/-1, /*KeepEmpty=*/true);
  if (D.size() % 2)
    return false;
  for (size_t I = 0; I != D.size(); I += 2)
    if (contentHash(D[I]) != D[I + 1])
      return false;
  Line.getAsInteger(10, Out.ErrorLine);
  Out.Output = Output.str();
  return true;
}

llvm::Triple NativeBuildCache::nativeTriple(const Settings &S) {
  return llvm::Triple(S.Target.empty() ? llvm::sys::getDefaultTargetTriple()
                                       : S.Target);
}

/// Options of the compiles that make and use a precompiled header: a header
/// whose time changed but not its content does not invalidate it (the cache
/// keys follow content).
static const char *const PchOptions[] = {"-Xclang",
                                         "-fvalidate-ast-input-files-content"};

std::vector<std::string> NativeBuildCache::baseOptions(bool Link) const {
  // C++ driver semantics (the C++ standard library is linked), whatever name
  // this executable was started by.
  std::vector<std::string> V{"--driver-mode=g++"};
  if (!S.Target.empty())
    V.push_back("--target=" + S.Target);
  llvm::append_range(V, S.PassThrough);
  llvm::Triple T = nativeTriple(S);
  // The MSVC target: the DLL runtime of the module files (/MD or /MDd), so
  // that the generated entry and the library share one heap.
  // With the platform runtime libraries: the package has no compiler-rt for
  // it, and a triple with a version (as module files record it) does not
  // find the configuration file that says so.
  if (T.isWindowsMSVCEnvironment()) {
    V.push_back(S.DebugRuntime ? "-fms-runtime-lib=dll_dbg"
                               : "-fms-runtime-lib=dll");
    V.push_back("--rtlib=platform");
  }
  bool PIC = !T.isOSWindows();
  if (Link) {
    V.push_back("-shared");
    if (PIC)
      V.push_back("-fPIC");
    return V;
  }
  // The language options are those of the compilation, in PassThrough.
  llvm::append_range(V, S.CompileOptions);
  if (PIC)
    V.push_back("-fPIC");
  return V;
}

void NativeBuildCache::reportCompileError(SourceLocation Loc, const Source &Src,
                                          const Failure &F) {
  if (!Src.OnCompileError || !Src.OnCompileError(F.ErrorLine))
    Diags.Report(Loc, diag::err_native_source_compile) << Src.describe();
  Diags.Report(Loc, diag::note_native_source_output) << 0 << F.Output;
}

/// The sources of one buildObjects() call: for each, its path (a file), its
/// key (its content, how it is compiled, the compiler), the key its object
/// is under (with the precompiled header it is compiled with, if any) and
/// that header.
struct NativeBuildCache::Batch {
  NativeBuildCache &C;
  SourceLocation Loc;
  ArrayRef<Source> Sources;
  std::vector<Object> &Objects;
  /// The options of every compile.
  std::vector<std::string> Options;
  std::vector<std::string> Paths, SourceKeys, Keys, Pch;
  bool Ok = true;

  Batch(NativeBuildCache &C, SourceLocation Loc, ArrayRef<Source> Sources,
        std::vector<Object> &Objects, StringRef Options)
      : C(C), Loc(Loc), Sources(Sources), Objects(Objects),
        Options(C.compileOptions(Options)), Paths(Sources.size()),
        SourceKeys(Sources.size()), Pch(Sources.size()) {
    Objects.assign(Sources.size(), Object());
  }

  /// The keys of the sources; false after an error if a file cannot be read.
  bool readSources() {
    std::string OptKey = keyText(Options);
    for (size_t I = 0; I != Sources.size(); ++I) {
      std::string Content;
      if (!read(I, Content))
        return false;
      Hasher H;
      H.add(C.Identity);
      H.add(OptKey);
      // How it is compiled, when not as its name says (a module interface).
      if (!Sources[I].Language.empty() || Sources[I].ModuleInterface)
        H.add(Sources[I].Language + (Sources[I].ModuleInterface ? "+pcm" : ""));
      H.add(Content);
      SourceKeys[I] = H.hex();
    }
    Keys = SourceKeys;
    return true;
  }

  /// A source with a prelude: compiled with its precompiled header, under a
  /// key of its own (the header's object key is part of it). The header is
  /// the same for every module: built without module files.
  void addPrecompiledHeaders() {
    std::vector<std::string> PreludeOpts;
    forEachOption(Options, llvm::opt::Visibility(options::ClangOption),
                  [&](const llvm::opt::Arg &A, ArrayRef<std::string> Words) {
                    if (!A.getOption().matches(options::OPT_fmodule_file))
                      llvm::append_range(PreludeOpts, Words);
                  });
    for (size_t I = 0; I != Sources.size(); ++I) {
      if (Sources[I].Prelude.empty())
        continue;
      C.finishPrepare();
      Object P;
      if (!C.buildPrelude(Sources[I].Prelude, PreludeOpts, P))
        continue;
      Pch[I] = P.Path;
      Hasher H;
      H.add(SourceKeys[I]);
      H.add("pch");
      H.add(P.Key);
      Keys[I] = H.hex();
    }
  }

  /// Takes the objects of the sources \p Which from the cache, builds them
  /// here, or waits for another compiler that builds them. \p Retry gets
  /// those that did not compile with their precompiled header.
  void build(ArrayRef<size_t> Which, SmallVectorImpl<size_t> &Retry) {
    SmallVector<size_t, 8> Mine, Theirs;
    std::vector<CacheLock> Held;
    for (size_t I : Which) {
      if (found(I))
        continue;
      bool LockError;
      CacheLock L = tryLock(join(C.Root, "lock", Keys[I]), LockError);
      if (!L && !LockError) {
        Theirs.push_back(I);
        continue;
      }
      if (L)
        Held.push_back(std::move(L));
      Mine.push_back(I);
    }
    Ok &= run(Mine, &Retry);
    // Released before waiting for others, who may wait for these.
    Held.clear();
    for (size_t I : Theirs)
      waitFor(I, Retry);
  }

private:
  /// The text of source \p I.
  bool read(size_t I, std::string &Content) {
    if (Sources[I].Text) {
      Content = *Sources[I].Text;
      return true;
    }
    SmallString<256> P(Sources[I].Name);
    C.makeAbsolute(P);
    Paths[I] = std::string(P);
    auto Buf = llvm::MemoryBuffer::getFile(Paths[I], /*IsText=*/false,
                                           /*RequiresNullTerminator=*/false);
    if (!Buf) {
      C.Diags.Report(Loc, diag::err_native_source_read)
          << Sources[I].Name << Buf.getError().message();
      return false;
    }
    Content = (*Buf)->getBuffer().str();
    return true;
  }

  void remark(size_t I, VerboseWhat What, StringRef Command = "") {
    if (C.S.Verbose)
      C.Diags.Report(Loc, diag::remark_native_source)
          << 0 << Sources[I].describe() << What << Command;
  }

  /// Whether the object of source \p I is in the cache, or the failure of
  /// its compile (reported).
  bool found(size_t I) {
    if (C.lookupObject(Keys[I], Objects[I])) {
      remark(I, FoundInCache);
      return true;
    }
    // Failures are recorded for the compile without a precompiled header.
    Failure F;
    if (!C.lookupFailure(SourceKeys[I], F))
      return false;
    remark(I, FoundInCache);
    C.reportCompileError(Loc, Sources[I], F);
    Ok = false;
    return true;
  }

  /// The build of source \p I by another compiler: waits, then takes the
  /// object or the failure it recorded, or builds it here if it built
  /// nothing. A unit taken over is built before the next wait: a compiler
  /// waits holding no lock, so two cannot wait for each other.
  void waitFor(size_t I, SmallVectorImpl<size_t> &Retry) {
    std::string Lock = join(C.Root, "lock", Keys[I]);
    Failure F;
    bool Failed = false;
    Waited W;
    CacheLock L = lockOrWait(
        Lock,
        [&] {
          return C.lookupObject(Keys[I], Objects[I]) ||
                 (Failed = C.lookupFailure(SourceKeys[I], F));
        },
        W);
    if (W == Waited::Mine) {
      size_t One[] = {I};
      Ok &= run(One, &Retry);
    } else if (W == Waited::TimedOut) {
      C.Diags.Report(Loc, diag::err_native_source_locked)
          << Sources[I].describe() << StaleAfter.count() / 60 << Lock + ".lock";
      Ok = false;
    } else if (Failed) {
      C.reportCompileError(Loc, Sources[I], F);
      Ok = false;
    } else {
      remark(I, BuiltByOther);
    }
  }

  /// Compiles the sources \p Which here, several at once. A source that
  /// does not compile with its precompiled header goes to \p Retry instead
  /// (its failure is not recorded).
  bool run(ArrayRef<size_t> Which, SmallVectorImpl<size_t> *Retry) {
    if (Which.empty())
      return true;
    llvm::TimeTraceScope Trace("NativeCompile");
    sweepTmp(join(C.Root, "tmp"));
    std::string Tag = "." + std::to_string(llvm::sys::Process::getProcessId());
    std::vector<std::string> Tmp, Input;
    std::vector<std::vector<std::string>> Commands;
    for (size_t I : Which) {
      Tmp.push_back(join(C.Root, "tmp", Keys[I] + Tag));
      Input.push_back(input(I, Tmp.back()));
      Commands.push_back(command(I, Tmp.back(), Input.back()));
    }
    std::vector<NativeUnitBuilder::Result> Results(Which.size());
    {
      llvm::DefaultThreadPool Pool(llvm::hardware_concurrency(C.S.Jobs));
      for (size_t K = 0; K != Which.size(); ++K)
        Pool.async([&, K] {
          Results[K] =
              C.Builder->run(C.Driver, ArrayRef(Commands[K]).drop_front(),
                             Tmp[K] + ".out", Tmp[K] + ".dia");
        });
      Pool.wait();
    }
    bool Done = true;
    for (size_t K = 0; K != Which.size(); ++K) {
      size_t I = Which[K];
      Done &= finish(I, Tmp[K], Input[K], Results[K], Retry);
      llvm::sys::fs::remove(Tmp[K] + ".d");
      llvm::sys::fs::remove(Tmp[K] + ".o");
      llvm::sys::fs::remove(Tmp[K] + ".pcm");
      if (Sources[I].Text)
        llvm::sys::fs::remove(Input[K]);
    }
    return Done;
  }

  /// The file source \p I is compiled from: generated text is written to a
  /// temporary file beside \p Tmp.
  std::string input(size_t I, const std::string &Tmp) {
    if (!Sources[I].Text)
      return Paths[I];
    std::string In = Tmp + ".cpp";
    std::error_code EC;
    llvm::raw_fd_ostream OS(In, EC, llvm::sys::fs::OF_None);
    if (!EC)
      OS << *Sources[I].Text;
    return In;
  }

  /// The compile of source \p I from \p In, its outputs beside \p Tmp.
  std::vector<std::string> command(size_t I, const std::string &Tmp,
                                   const std::string &In) {
    std::vector<std::string> Args{C.Driver};
    llvm::append_range(Args, Options);
    llvm::append_range(Args, C.S.DiagnosticOptions);
    if (!Pch[I].empty()) {
      llvm::append_range(Args, PchOptions);
      Args.push_back("-include-pch");
      Args.push_back(Pch[I]);
    }
    for (const char *A : {"-c", "-MD", "-MF"})
      Args.push_back(A);
    Args.push_back(Tmp + ".d");
    if (Sources[I].ModuleInterface)
      Args.push_back("-fmodule-output=" + Tmp + ".pcm");
    if (!Sources[I].Language.empty()) {
      Args.push_back("-x");
      Args.push_back(Sources[I].Language);
    }
    Args.push_back(In);
    Args.push_back("-o");
    Args.push_back(Tmp + ".o");
    remark(I, Compiling, commandText(Args));
    return Args;
  }

  /// What the compile \p R of source \p I gave: its object stored, its
  /// failure recorded and reported, or a retry without its precompiled
  /// header.
  bool finish(size_t I, const std::string &Tmp, const std::string &In,
              const NativeUnitBuilder::Result &R,
              SmallVectorImpl<size_t> *Retry) {
    if (R.Started && !R.Ok && Retry && !Pch[I].empty()) {
      // Compiled again without the precompiled header, which reports and
      // records the result.
      Retry->push_back(I);
      return true;
    }
    if (!R.Started) {
      C.Diags.Report(Loc, diag::err_native_source_run)
          << C.Driver << 0 << Sources[I].describe() << R.Error;
      return false;
    }
    if (!R.Ok) {
      // Kept as an object is: a compile that failed fails again until its
      // source, its options or one of its inputs changes.
      std::vector<std::string> Deps = readDepfile(Tmp + ".d", In);
      llvm::append_range(Deps, moduleFilesOf(Options));
      Failure F{R.FirstErrorFile == In ? R.FirstErrorLine : 0, R.Output};
      C.recordFailure(Keys[I], Deps, F);
      C.reportCompileError(Loc, Sources[I], F);
      return false;
    }
    return store(I, Tmp, In);
  }

  /// Moves the object of source \p I (and its module file) into the cache.
  bool store(size_t I, const std::string &Tmp, const std::string &In) {
    Object O;
    C.recordObject(Keys[I], readDepfile(Tmp + ".d", In), O);
    O.Path = join(C.Root, "obj", O.Key + ".o");
    // The module file first: an object in place means both are.
    if (Sources[I].ModuleInterface) {
      O.ModuleFile = join(C.Root, "obj", O.Key + ".pcm");
      if (!moveIntoPlace(Tmp + ".pcm", O.ModuleFile))
        O.ModuleFile.clear();
    }
    if ((!Sources[I].ModuleInterface || !O.ModuleFile.empty()) &&
        moveIntoPlace(Tmp + ".o", O.Path)) {
      Objects[I] = std::move(O);
      return true;
    }
    C.Diags.Report(Loc, diag::err_native_source_store)
        << 0 << Sources[I].describe() << C.Root << "cannot rename the object";
    return false;
  }
};

bool NativeBuildCache::checkBuilder(SourceLocation Loc,
                                    const Source *Compiled) {
  if (Driver.empty()) {
    Diags.Report(Loc, diag::err_native_source_no_driver);
    return false;
  }
  if (Builder)
    return true;
  Diags.Report(Loc, diag::err_native_source_run)
      << Driver << (Compiled ? 0 : 1)
      << (Compiled ? Compiled->describe() : std::string()) << NoBuilder;
  return false;
}

bool NativeBuildCache::buildObjects(SourceLocation Loc,
                                    ArrayRef<Source> Sources, StringRef Options,
                                    std::vector<Object> &Objects) {
  // The cache and the native compiler are outside the compilation's file
  // system: this bypasses the IO sandbox of -cc1, as loading the library
  // does.
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  if (!checkBuilder(Loc, Sources.data()))
    return false;
  for (const char *D : {"manifest", "obj", "lib", "lock", "tmp", "failed"})
    llvm::sys::fs::create_directories(join(Root, D));
  Batch B(*this, Loc, Sources, Objects, Options);
  if (!B.readSources())
    return false;
  B.addPrecompiledHeaders();
  SmallVector<size_t, 8> All, Retry, Unused;
  for (size_t I = 0; I != Sources.size(); ++I)
    All.push_back(I);
  B.build(All, Retry);
  // Those that did not compile with their precompiled header: without it.
  for (size_t I : Retry) {
    B.Pch[I].clear();
    B.Keys[I] = B.SourceKeys[I];
  }
  B.build(Retry, Unused);
  return B.Ok;
}

std::vector<std::string>
NativeBuildCache::compileOptions(StringRef Options) const {
  std::vector<std::string> Opts = baseOptions(/*Link=*/false);
  llvm::append_range(Opts, splitOptions(Options));
  // -Xnative arguments come last: they add or override anything.
  llvm::append_range(Opts, S.Extra);
  return Opts;
}

bool NativeBuildCache::buildPrelude(StringRef Prelude,
                                    ArrayRef<std::string> Opts, Object &Out) {
  llvm::TimeTraceScope Trace("NativePrelude");
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  if (Driver.empty() || !Builder)
    return false;
  for (const char *D : {"manifest", "obj", "lock", "tmp", "failed"})
    llvm::sys::fs::create_directories(join(Root, D));
  Hasher H;
  H.add(Identity);
  H.add(keyText(Opts));
  H.add("c++-header+pch");
  H.add(Prelude);
  std::string Key = H.hex();
  Failure F;
  if (lookupObject(Key, Out, ".pch"))
    return true;
  if (lookupFailure(Key, F))
    return false;
  std::string Lock = join(Root, "lock", Key);
  Waited W;
  CacheLock Held =
      lockOrWait(Lock, [&] { return lookupObject(Key, Out, ".pch"); }, W);
  // Without it after the wait, the units compile without the header.
  if (W != Waited::Mine)
    return W == Waited::Done;
  return compilePrelude(Prelude, Opts, Key, Out);
}

bool NativeBuildCache::compilePrelude(StringRef Prelude,
                                      ArrayRef<std::string> Opts,
                                      const std::string &Key, Object &Out) {
  // The header stays in the cache: the precompiled header names it.
  std::string Tmp =
      join(Root, "tmp",
           Key + "." + std::to_string(llvm::sys::Process::getProcessId()));
  std::string Header = join(Root, "obj", Key + ".h");
  bool Ok = false;
  {
    std::error_code EC;
    llvm::raw_fd_ostream OS(Tmp + ".h", EC, llvm::sys::fs::OF_None);
    if (!EC)
      OS << Prelude;
  }
  if (moveIntoPlace(Tmp + ".h", Header)) {
    std::vector<std::string> Args{Driver};
    llvm::append_range(Args, Opts);
    llvm::append_range(Args, PchOptions);
    for (const char *A : {"-c", "-MD", "-MF"})
      Args.push_back(A);
    Args.push_back(Tmp + ".d");
    for (const char *A : {"-x", "c++-header"})
      Args.push_back(A);
    Args.push_back(Header);
    Args.push_back("-o");
    Args.push_back(Tmp + ".pch");
    NativeUnitBuilder::Result R =
        Builder->run(Driver, ArrayRef(Args).drop_front(), Tmp + ".out");
    std::vector<std::string> Deps = readDepfile(Tmp + ".d");
    if (R.Ok) {
      recordObject(Key, Deps, Out);
      Out.Path = join(Root, "obj", Out.Key + ".pch");
      Ok = moveIntoPlace(Tmp + ".pch", Out.Path);
    } else if (R.Started) {
      recordFailure(Key, Deps, Failure{0, R.Output});
    }
  }
  llvm::sys::fs::remove(Tmp + ".h");
  llvm::sys::fs::remove(Tmp + ".d");
  llvm::sys::fs::remove(Tmp + ".pch");
  return Ok;
}

void NativeBuildCache::prepare(StringRef Prelude) {
  if (Preparing.joinable() || Driver.empty() || !Builder)
    return;
  // Its own cache object: the content hashes it computes are taken over when
  // it is joined.
  auto Mine = std::make_shared<NativeBuildCache>(Diags, S);
  Preparer = Mine;
  Preparing = std::thread([Mine, P = Prelude.str(), Opts = compileOptions("")] {
    Object O;
    Mine->buildPrelude(P, Opts, O);
  });
}

void NativeBuildCache::finishPrepare() {
  if (!Preparing.joinable())
    return;
  llvm::TimeTraceScope Trace("NativePrepareWait");
  Preparing.join();
  for (const auto &E : Preparer->ContentHashes)
    ContentHashes.try_emplace(E.getKey(), E.getValue());
  Preparer.reset();
}

bool NativeBuildCache::minimalLinks() const {
  return nativeTriple(S).isOSBinFormatELF() && !isWindowsHost();
}

std::string NativeBuildCache::buildLibrary(SourceLocation Loc,
                                           ArrayRef<Object> Objects,
                                           StringRef Options, bool Minimal) {
  llvm::TimeTraceScope Trace("NativeLink");
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  if (!checkBuilder(Loc, /*Compiled=*/nullptr))
    return "";
  Minimal &= minimalLinks();
  std::vector<std::string> Opts = baseOptions(/*Link=*/true);
  if (Minimal)
    Opts.push_back("-nodefaultlibs");
  else
    llvm::append_range(Opts, splitOptions(Options));
  // -Xnative arguments come last: they add or override anything.
  llvm::append_range(Opts, S.Extra);
  std::vector<std::string> Sorted;
  for (const Object &O : Objects)
    Sorted.push_back(O.Key);
  llvm::sort(Sorted);
  Hasher H;
  H.add(Identity);
  H.add(keyText(Sorted));
  H.add(keyText(Opts));
  std::string Key = H.hex();
  std::string Lib = join(Root, "lib", Key + librarySuffix());
  std::string Lock = join(Root, "lock", Key);
  // After the wait, linked here without the lock: the library moves into
  // place whole.
  Waited W;
  CacheLock Held =
      lockOrWait(Lock, [&] { return llvm::sys::fs::exists(Lib); }, W);
  if (W == Waited::Done) {
    if (S.Verbose)
      Diags.Report(Loc, diag::remark_native_source)
          << 1 << Lib << FoundInCache << "";
    return Lib;
  }
  return linkLibrary(Loc, Objects, Opts, Key, Lib) ? Lib : "";
}

bool NativeBuildCache::linkLibrary(SourceLocation Loc, ArrayRef<Object> Objects,
                                   ArrayRef<std::string> Opts,
                                   const std::string &Key,
                                   const std::string &Lib) {
  std::string Tmp =
      join(Root, "tmp",
           Key + "." + std::to_string(llvm::sys::Process::getProcessId()));
  std::string TmpLib = Tmp + librarySuffix();
  std::vector<std::string> Args{Driver};
  llvm::append_range(Args, Opts);
  for (const Object &O : Objects)
    Args.push_back(O.Path);
  Args.push_back("-o");
  Args.push_back(TmpLib);
  if (S.Verbose)
    Diags.Report(Loc, diag::remark_native_source) << 1 << Lib << Linking << "";
  NativeUnitBuilder::Result R =
      Builder->run(Driver, ArrayRef(Args).drop_front(), Tmp + ".out");
  bool Ok = true;
  if (!R.Started) {
    Diags.Report(Loc, diag::err_native_source_run)
        << Driver << 1 << "" << R.Error;
    Ok = false;
  } else if (!R.Ok) {
    Diags.Report(Loc, diag::err_native_source_link);
    Diags.Report(Loc, diag::note_native_source_output) << 1 << R.Output;
    Ok = false;
  } else if (!moveIntoPlace(TmpLib, Lib)) {
    Diags.Report(Loc, diag::err_native_source_store)
        << 1 << "" << Root << "cannot rename the library";
    Ok = false;
  }
  llvm::sys::fs::remove(TmpLib);
  return Ok;
}

/// For the MSVC target: whether the DLL \p Obj uses the DLL runtime of the
/// native code: vcruntime140.dll (/MD) or vcruntime140d.dll (/MDd, with
/// \p DebugRuntime); false after an error.
static bool checkDllRuntime(DiagnosticsEngine &Diags, SourceLocation Loc,
                            StringRef Dll,
                            const llvm::object::COFFObjectFile &Obj,
                            bool DebugRuntime) {
  bool Release = false, Debug = false;
  for (const llvm::object::ImportDirectoryEntryRef &I :
       Obj.import_directories()) {
    StringRef Name;
    if (I.getName(Name))
      continue;
    Release |= Name.equals_insensitive("vcruntime140.dll");
    Debug |= Name.starts_with_insensitive("vcruntime140d");
  }
  if (!Release && !Debug) {
    Diags.Report(Loc, diag::err_native_msvc_runtime) << 1 << Dll;
    Diags.Report(Loc, diag::note_native_msvc_runtime) << 0;
    return false;
  }
  if (Debug != DebugRuntime) {
    Diags.Report(Loc, diag::err_native_msvc_runtime_mixed)
        << 1 << Dll << Debug << DebugRuntime;
    Diags.Report(Loc, diag::note_native_msvc_runtime) << 1;
    return false;
  }
  return true;
}

/// Whether the export at \p RVA of \p Obj is data: not in a section of code.
static bool isDataExport(const llvm::object::COFFObjectFile &Obj,
                         uint32_t RVA) {
  for (const llvm::object::SectionRef &Sec : Obj.sections()) {
    const llvm::object::coff_section *CS = Obj.getCOFFSection(Sec);
    if (RVA >= CS->VirtualAddress && RVA < CS->VirtualAddress + CS->VirtualSize)
      return !(CS->Characteristics & (llvm::COFF::IMAGE_SCN_CNT_CODE |
                                      llvm::COFF::IMAGE_SCN_MEM_EXECUTE));
  }
  return true;
}

/// The named exports of the DLL \p Obj; an error if they cannot be read.
static llvm::Error
dllExports(const llvm::object::COFFObjectFile &Obj,
           std::vector<llvm::object::COFFShortExport> &Exports) {
  for (const llvm::object::ExportDirectoryEntryRef &E :
       Obj.export_directories()) {
    StringRef Name;
    uint32_t RVA = 0;
    bool Forwarder = false;
    if (llvm::Error Err = E.getSymbolName(Name))
      return Err;
    if (llvm::Error Err = E.isForwarder(Forwarder))
      return Err;
    if (Name.empty())
      continue;
    llvm::object::COFFShortExport X;
    X.Name = Name.str();
    if (!Forwarder && !E.getExportRVA(RVA))
      X.Data = isDataExport(Obj, RVA);
    Exports.push_back(std::move(X));
  }
  return llvm::Error::success();
}

std::string NativeBuildCache::importLibrary(SourceLocation Loc, StringRef Dll) {
  // Content-addressed: a rebuilt DLL gets a new import library.
  std::string Hash = contentHash(Dll);
  auto Fail = [&](const Twine &Why) {
    Diags.Report(Loc, diag::err_native_implib) << Dll << Why.str();
    return std::string();
  };
  if (Hash.empty())
    return Fail("the file cannot be read");
  llvm::sys::fs::create_directories(join(Root, "implib"));
  // For the MSVC target an import library of its form (.lib), else of the
  // mingw form.
  bool MSVC = nativeTriple(S).isWindowsMSVCEnvironment();
  std::string Path = join(Root, "implib", Hash + (MSVC ? ".lib" : ".dll.a"));
  if (llvm::sys::fs::exists(Path))
    return Path;
  auto Bin = llvm::object::createBinary(Dll);
  if (!Bin)
    return Fail(llvm::toString(Bin.takeError()));
  auto *Obj = dyn_cast<llvm::object::COFFObjectFile>(Bin->getBinary());
  if (!Obj || !Obj->getDOSHeader())
    return Fail("it is not a DLL");
  // Code for the MSVC target uses a DLL runtime, the same as the native code.
  if (MSVC && !checkDllRuntime(Diags, Loc, Dll, *Obj, S.DebugRuntime))
    return std::string();
  std::vector<llvm::object::COFFShortExport> Exports;
  if (llvm::Error Err = dllExports(*Obj, Exports))
    return Fail(llvm::toString(std::move(Err)));
  std::string Tmp =
      join(Root, "tmp",
           Hash + "." + std::to_string(llvm::sys::Process::getProcessId()) +
               (MSVC ? ".lib" : ".dll.a"));
  llvm::sys::fs::create_directories(join(Root, "tmp"));
  // The DLL is imported by its file name: the loader takes the one already
  // loaded (-fnative-macro-lib= libraries are loaded first).
  if (llvm::Error Err = llvm::object::writeImportLibrary(
          llvm::sys::path::filename(Dll), Tmp, Exports,
          static_cast<llvm::COFF::MachineTypes>(Obj->getMachine()),
          /*MinGW=*/!MSVC))
    return Fail(llvm::toString(std::move(Err)));
  if (!moveIntoPlace(Tmp, Path)) {
    llvm::sys::fs::remove(Tmp);
    return Fail("cannot store it in the cache");
  }
  return Path;
}

std::string NativeBuildCache::linkOptionsFor(SourceLocation Loc,
                                             StringRef Lib) {
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  SmallString<256> P(Lib);
  makeAbsolute(P);
  llvm::sys::path::native(P);
  if (nativeTriple(S).isOSWindows()) {
    std::string Imp = importLibrary(Loc, P);
    return Imp.empty() ? "" : " \"" + Imp + "\"";
  }
  return " \"" + std::string(P) + "\" \"-Wl,-rpath," +
         std::string(llvm::sys::path::parent_path(P)) + "\"";
}

/// \p Dir / \p Name (join adds a separator for an empty last part).
static std::string child(StringRef Dir, StringRef Name) {
  SmallString<256> P(Dir);
  llvm::sys::path::append(P, Name);
  return std::string(P);
}

std::string NativeBuildCache::loadCopy(StringRef Lib, std::string &Err) {
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  // The copy is made from the bytes hashed: a library being rewritten is
  // never copied under the hash of other content.
  // Read, not mapped: a mapped file cannot be rewritten on Windows.
  auto Buf = llvm::MemoryBuffer::getFile(Lib, /*IsText=*/false,
                                         /*RequiresNullTerminator=*/false,
                                         /*IsVolatile=*/true);
  if (!Buf) {
    Err = "the file cannot be read";
    return "";
  }
  StringRef C = (*Buf)->getBuffer();
  Hasher H;
  H.add(C);
  std::string Hash = H.hex();
  std::string Dir = join(Root, "load", Hash);
  std::string Name = std::string(llvm::sys::path::filename(Lib));
  std::string Copy = child(Dir, Name);
  // When it was last used: copies used recently are kept. Written first,
  // so that a sweep does not take a copy being made.
  std::error_code EC = llvm::sys::fs::create_directories(Dir);
  if (!EC) {
    std::error_code UsedEC;
    llvm::raw_fd_ostream Used(child(Dir, "used"), UsedEC,
                              llvm::sys::fs::OF_None);
  }
  if (!llvm::sys::fs::exists(Copy)) {
    // The copy appears whole or not at all: written beside its name and
    // renamed by handle (another compiler may make the same one, with the
    // same content). A directory is not renamed: on Windows that can wait
    // for 30 s after a file in it was written.
    if (llvm::Error E = EC ? llvm::errorCodeToError(EC)
                           : llvm::writeToOutput(Copy, [&](raw_ostream &OS) {
                               OS << C;
                               return llvm::Error::success();
                             })) {
      std::string Msg = llvm::toString(std::move(E));
      if (!llvm::sys::fs::exists(Copy)) {
        Err = "it cannot be copied into the cache " + Root + ": " + Msg;
        return "";
      }
    }
    sweepLoadCopies(Hash);
  }
  return Copy;
}

void NativeBuildCache::sweepLoadCopies(StringRef Keep) {
  std::error_code EC;
  std::string Load = child(Root, "load");
  auto Now = std::chrono::system_clock::now();
  for (llvm::sys::fs::directory_iterator It(Load, EC), End; !EC && It != End;
       It.increment(EC)) {
    StringRef Name = llvm::sys::path::filename(It->path());
    if (Name == Keep)
      continue;
    llvm::sys::fs::file_status St;
    if (!llvm::sys::fs::status(child(It->path(), "used"), St) &&
        Now - St.getLastModificationTime() < StaleAfter)
      continue;
    llvm::sys::fs::remove_directories(It->path(), /*IgnoreErrors=*/true);
  }
}

std::string NativeBuildCache::buildSourceLibrary(SourceLocation Loc,
                                                 ArrayRef<std::string> Files,
                                                 StringRef Options) {
  std::vector<Source> Sources;
  for (const std::string &F : Files)
    Sources.push_back({F, std::nullopt});
  std::vector<Object> Objects;
  if (!buildObjects(Loc, Sources, Options, Objects))
    return "";
  return buildLibrary(Loc, Objects, Options);
}
