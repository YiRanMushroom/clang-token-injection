//===--- NativeBuildCache.cpp - Native code built from source -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the cache of native objects and libraries built from
// source. The on-disk format (layout, keys, manifest
// lines, locks) is that of the GCC implementation, so that one cache
// directory serves both compilers; the code is written from its description,
// not taken from GCC.
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/NativeBuildCache.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/Version.h"
#include "clang/Lex/PreprocessorOptions.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Object/COFF.h"
#include "llvm/Object/COFFImportFile.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/IOSandbox.h"
#include "llvm/Support/MD5.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/Program.h"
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

/// A lock or a file of another compiler older than this is left behind by
/// a compiler that died.
constexpr std::chrono::seconds StaleAfter(600);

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

/// Take the lock \p Path (created exclusively); one older than ten minutes
/// is taken over.
bool tryLock(StringRef Path) {
  for (int Attempt = 0; Attempt < 2; ++Attempt) {
    int FD;
    if (!llvm::sys::fs::openFileForWrite(Path, FD, llvm::sys::fs::CD_CreateNew,
                                         llvm::sys::fs::OF_None)) {
      llvm::sys::Process::SafelyCloseFileDescriptor(FD);
      return true;
    }
    llvm::sys::fs::file_status St;
    if (!llvm::sys::fs::status(Path, St) &&
        std::chrono::system_clock::now() - St.getLastModificationTime() >
            StaleAfter)
      llvm::sys::fs::remove(Path);
    else
      return false;
  }
  return false;
}

/// Wait until the lock \p Path is gone (at most ten minutes).
void waitForLock(StringRef Path) {
  auto Start = std::chrono::steady_clock::now();
  while (llvm::sys::fs::exists(Path) &&
         std::chrono::steady_clock::now() - Start < StaleAfter)
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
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

/// \p Arg quoted for a response file read with the host's tokenization
/// (GNU: backslash escapes; Windows: backslashes are literal except before a
/// quote).
std::string quoteForResponseFile(StringRef Arg, bool Windows) {
  std::string Out = "\"";
  if (!Windows) {
    for (char C : Arg) {
      if (C == '"' || C == '\\')
        Out += '\\';
      Out += C;
    }
  } else {
    size_t Backslashes = 0;
    for (char C : Arg) {
      if (C == '\\') {
        ++Backslashes;
        continue;
      }
      if (C == '"')
        Out.append(Backslashes * 2 + 1, '\\');
      else
        Out.append(Backslashes, '\\');
      Backslashes = 0;
      Out += C;
    }
    Out.append(Backslashes * 2, '\\');
  }
  return Out + "\"";
}

/// A native compile or link: run \p Args (Args[0] the driver), its output
/// and errors in \p OutputFile; a command line too long for the host goes
/// through the response file \p ResponseFile. Called on worker threads.
struct JobResult {
  bool Started = false;
  bool Ok = false;
  std::string Error;
  std::string Output;
};

JobResult runJob(std::vector<std::string> Args, StringRef OutputFile,
                 StringRef ResponseFile) {
  JobResult R;
  SmallVector<StringRef, 32> Refs(Args.begin(), Args.end());
  bool UsedResponseFile = false;
  if (!llvm::sys::commandLineFitsWithinSystemLimits(Args[0], Refs)) {
    std::error_code EC;
    llvm::raw_fd_ostream OS(ResponseFile, EC, llvm::sys::fs::OF_None);
    if (EC) {
      R.Error = EC.message();
      return R;
    }
    bool Windows = isWindowsHost();
    for (size_t I = 1; I < Args.size(); ++I)
      OS << quoteForResponseFile(Args[I], Windows) << '\n';
    OS.close();
    std::string At = ("@" + ResponseFile).str();
    Args.resize(1);
    Args.push_back(At);
    Refs = {Args[0], Args[1]};
    UsedResponseFile = true;
  }
  std::optional<StringRef> Redirects[] = {StringRef(""), OutputFile,
                                          OutputFile};
  bool ExecFailed = false;
  int RC = llvm::sys::ExecuteAndWait(Args[0], Refs, std::nullopt, Redirects,
                                     /*SecondsToWait=*/0, /*MemoryLimit=*/0,
                                     &R.Error, &ExecFailed);
  R.Started = !ExecFailed;
  R.Ok = R.Started && RC == 0;
  readFile(OutputFile, R.Output);
  llvm::sys::fs::remove(OutputFile);
  if (UsedResponseFile)
    llvm::sys::fs::remove(ResponseFile);
  while (!R.Output.empty() && llvm::isSpace(R.Output.back()))
    R.Output.pop_back();
  return R;
}

std::string commandText(ArrayRef<std::string> Args) {
  return llvm::join(Args, " ");
}

enum VerboseWhat { FoundInCache, Compiling, Linking, BuiltByOther };

} // namespace

NativeBuildCache::NativeBuildCache(DiagnosticsEngine &Diags, Settings Set)
    : Diags(Diags), S(std::move(Set)) {
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  // The cache root, absolute (the library is loaded by its path).
  SmallString<256> R;
  if (!S.CacheDir.empty()) {
    R = S.CacheDir;
  } else {
    std::optional<std::string> Base;
    if (isWindowsHost()) {
      Base = llvm::sys::Process::GetEnv("LOCALAPPDATA");
    } else {
      Base = llvm::sys::Process::GetEnv("XDG_CACHE_HOME");
      if (!Base || Base->empty())
        if (std::optional<std::string> Home =
                llvm::sys::Process::GetEnv("HOME"))
          Base = *Home + "/.cache";
    }
    R = Base && !Base->empty() ? *Base : std::string(".");
    llvm::sys::path::append(R, "gtl-native");
  }
  makeAbsolute(R);
  llvm::sys::path::native(R);
  Root = std::string(R);

  // The driver is this compiler's own executable (the -cc1 tool is the
  // driver binary), never a compiler found on PATH. A tool that is not a
  // clang driver (clangd) uses the clang next to it.
  static int Anchor;
  Driver = llvm::sys::fs::getMainExecutable("clang", &Anchor);
  StringRef Stem = llvm::sys::path::stem(Driver);
  if (!Driver.empty() && !Stem.starts_with_insensitive("clang-cl") &&
      !(Stem.starts_with_insensitive("clang") &&
        (Stem.size() == 5 || Stem[5] == '+' || Stem[5] == '-'))) {
    SmallString<256> Sibling(llvm::sys::path::parent_path(Driver));
    llvm::sys::path::append(Sibling, "clang");
#ifdef _WIN32
    Sibling += ".exe";
#endif
    Driver = std::string(Sibling);
  }

  // The compiler identity: its version and its binary (path, size, time), so
  // that a rebuilt compiler does not reuse old objects. The driver and the
  // compiler are one binary here.
  Identity = getClangFullVersion();
  llvm::sys::fs::file_status St;
  if (!Driver.empty() && !llvm::sys::fs::status(Driver, St))
    Identity += "|" + Driver + ":" + std::to_string(St.getSize()) + ":" +
                std::to_string(llvm::sys::toTimeT(St.getLastModificationTime()));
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
  for (StringRef O : Options)
    if (O.consume_front("-fmodule-file="))
      Out.push_back(O.rsplit('=').second.empty() ? O.str()
                                                 : O.rsplit('=').second.str());
  return Out;
}

void NativeBuildCache::recordFailure(StringRef SourceKey,
                                     ArrayRef<std::string> Deps,
                                     StringRef Output) {
  // The inputs, each a tab and its path, a tab and its content hash; then
  // the output.
  std::string Text;
  for (const std::string &D : Deps)
    Text += '\t' + D + '\t' + contentHash(D);
  Text += '\n';
  Text += Output;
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

bool NativeBuildCache::lookupFailure(StringRef SourceKey, std::string &Output) {
  std::string F;
  if (!readFile(join(Root, "failed", SourceKey), F))
    return false;
  auto [Deps, Rest] = StringRef(F).split('\n');
  SmallVector<StringRef, 16> D;
  if (!Deps.empty())
    Deps.drop_front().split(D, '\t', /*MaxSplit=*/-1, /*KeepEmpty=*/true);
  if (D.size() % 2)
    return false;
  for (size_t I = 0; I != D.size(); I += 2)
    if (contentHash(D[I]) != D[I + 1])
      return false;
  Output = Rest.str();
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

void NativeBuildCache::reportCompileError(SourceLocation Loc,
                                          const Source &Src,
                                          StringRef Output) {
  if (!Src.OnCompileError || !Src.OnCompileError(Output))
    Diags.Report(Loc, diag::err_native_source_compile) << Src.Name;
  Diags.Report(Loc, diag::note_native_source_output) << 0 << Output;
}

bool NativeBuildCache::runJobs(SourceLocation Loc, ArrayRef<size_t> Which,
                               ArrayRef<Source> Sources,
                               ArrayRef<std::string> Paths,
                               ArrayRef<std::string> SourceKeys,
                               ArrayRef<std::string> CompileOptions,
                               std::vector<Object> &Objects,
                               ArrayRef<std::string> Pch,
                               SmallVectorImpl<size_t> *Retry) {
  if (Which.empty())
    return true;
  llvm::TimeTraceScope Trace("NativeCompile");
  std::string Tag = "." + std::to_string(llvm::sys::Process::getProcessId());
  std::vector<std::string> Tmp, Lock, Input;
  std::vector<std::vector<std::string>> Commands;
  bool Ok = true;
  for (size_t I : Which) {
    Tmp.push_back(join(Root, "tmp", SourceKeys[I] + Tag));
    Lock.push_back(join(Root, "lock", SourceKeys[I] + ".lock"));
    Input.push_back(Paths[I]);
    // Generated text: written to a temporary file and compiled from there.
    if (Sources[I].Text) {
      Input.back() = Tmp.back() + ".cpp";
      std::error_code EC;
      llvm::raw_fd_ostream OS(Input.back(), EC, llvm::sys::fs::OF_None);
      if (!EC)
        OS << *Sources[I].Text;
    }
    std::vector<std::string> Args{Driver};
    llvm::append_range(Args, CompileOptions);
    llvm::append_range(Args, S.DiagnosticOptions);
    if (I < Pch.size() && !Pch[I].empty()) {
      llvm::append_range(Args, PchOptions);
      Args.push_back("-include-pch");
      Args.push_back(Pch[I]);
    }
    for (const char *A : {"-c", "-MD", "-MF"})
      Args.push_back(A);
    Args.push_back(Tmp.back() + ".d");
    if (Sources[I].ModuleInterface)
      Args.push_back("-fmodule-output=" + Tmp.back() + ".pcm");
    if (!Sources[I].Language.empty()) {
      Args.push_back("-x");
      Args.push_back(Sources[I].Language);
    }
    Args.push_back(Input.back());
    Args.push_back("-o");
    Args.push_back(Tmp.back() + ".o");
    if (S.Verbose)
      Diags.Report(Loc, diag::remark_native_source)
          << 0 << Sources[I].Name << Compiling << commandText(Args);
    Commands.push_back(std::move(Args));
  }

  std::vector<JobResult> Results(Which.size());
  {
    llvm::DefaultThreadPool Pool(llvm::hardware_concurrency(S.Jobs));
    for (size_t K = 0; K != Which.size(); ++K)
      Pool.async([&, K] {
        Results[K] = runJob(Commands[K], Tmp[K] + ".out", Tmp[K] + ".rsp");
      });
    Pool.wait();
  }

  for (size_t K = 0; K != Which.size(); ++K) {
    size_t I = Which[K];
    const JobResult &R = Results[K];
    if (R.Started && !R.Ok && Retry && I < Pch.size() && !Pch[I].empty()) {
      // Compiled again without the precompiled header, which reports and
      // records the result.
      Retry->push_back(I);
    } else if (!R.Started) {
      Diags.Report(Loc, diag::err_native_source_run)
          << Driver << 0 << Sources[I].Name << R.Error;
      Ok = false;
    } else if (!R.Ok) {
      // Kept as an object is: a compile that failed fails again until its
      // source, its options or one of its inputs changes.
      std::vector<std::string> Deps = readDepfile(Tmp[K] + ".d", Input[K]);
      llvm::append_range(Deps, moduleFilesOf(CompileOptions));
      recordFailure(SourceKeys[I], Deps, R.Output);
      reportCompileError(Loc, Sources[I], R.Output);
      Ok = false;
    } else {
      Object O;
      recordObject(SourceKeys[I], readDepfile(Tmp[K] + ".d", Input[K]), O);
      O.Path = join(Root, "obj", O.Key + ".o");
      // The module file first: an object in place means both are.
      if (Sources[I].ModuleInterface) {
        O.ModuleFile = join(Root, "obj", O.Key + ".pcm");
        if (!moveIntoPlace(Tmp[K] + ".pcm", O.ModuleFile))
          O.ModuleFile.clear();
      }
      if ((!Sources[I].ModuleInterface || !O.ModuleFile.empty()) &&
          moveIntoPlace(Tmp[K] + ".o", O.Path)) {
        Objects[I] = std::move(O);
      } else {
        Diags.Report(Loc, diag::err_native_source_store)
            << 0 << Sources[I].Name << Root << "cannot rename the object";
        Ok = false;
      }
    }
    llvm::sys::fs::remove(Tmp[K] + ".d");
    llvm::sys::fs::remove(Tmp[K] + ".o");
    llvm::sys::fs::remove(Tmp[K] + ".pcm");
    if (Sources[I].Text)
      llvm::sys::fs::remove(Input[K]);
    llvm::sys::fs::remove(Lock[K]);
  }
  return Ok;
}

bool NativeBuildCache::buildObjects(SourceLocation Loc,
                                    ArrayRef<Source> Sources,
                                    StringRef Options,
                                    std::vector<Object> &Objects) {
  // The cache and the native compiler are outside the compilation's file
  // system: this bypasses the IO sandbox of -cc1, as loading the library
  // does.
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  if (Driver.empty()) {
    Diags.Report(Loc, diag::err_native_source_no_driver);
    return false;
  }
  for (const char *D : {"manifest", "obj", "lib", "lock", "tmp", "failed"})
    llvm::sys::fs::create_directories(join(Root, D));

  std::vector<std::string> Opts = compileOptions(Options);
  std::string OptKey = keyText(Opts);

  size_t N = Sources.size();
  std::vector<std::string> Paths(N), SourceKeys(N);
  Objects.assign(N, Object());
  for (size_t I = 0; I != N; ++I) {
    std::string Content;
    if (Sources[I].Text) {
      Content = *Sources[I].Text;
    } else {
      SmallString<256> P(Sources[I].Name);
      makeAbsolute(P);
      Paths[I] = std::string(P);
      auto Buf = llvm::MemoryBuffer::getFile(Paths[I], /*IsText=*/false,
                                             /*RequiresNullTerminator=*/false);
      if (!Buf) {
        Diags.Report(Loc, diag::err_native_source_read)
            << Sources[I].Name << Buf.getError().message();
        return false;
      }
      Content = (*Buf)->getBuffer().str();
    }
    Hasher H;
    H.add(Identity);
    H.add(OptKey);
    // How it is compiled, when not as its name says (a module interface).
    if (!Sources[I].Language.empty() || Sources[I].ModuleInterface)
      H.add(Sources[I].Language + (Sources[I].ModuleInterface ? "+pcm" : ""));
    H.add(Content);
    SourceKeys[I] = H.hex();
  }

  // A source with a prelude: compiled with its precompiled header, under a
  // key of its own (the header's object key is part of it).
  // The header is the same for every module: built without module files.
  std::vector<std::string> Pch(N), Keys = SourceKeys, PreludeOpts;
  for (const std::string &O : Opts)
    if (!StringRef(O).starts_with("-fmodule-file="))
      PreludeOpts.push_back(O);
  for (size_t I = 0; I != N; ++I) {
    if (Sources[I].Prelude.empty())
      continue;
    finishPrepare();
    Object P;
    if (!buildPrelude(Sources[I].Prelude, PreludeOpts, P))
      continue;
    Pch[I] = P.Path;
    Hasher H;
    H.add(SourceKeys[I]);
    H.add("pch");
    H.add(P.Key);
    Keys[I] = H.hex();
  }

  // Found in the cache, built here, or being built by another compiler.
  bool Ok = true;
  auto Build = [&](ArrayRef<size_t> Which, SmallVectorImpl<size_t> &Retry) {
    SmallVector<size_t, 8> Mine, Theirs;
    for (size_t I : Which) {
      std::string Output;
      if (lookupObject(Keys[I], Objects[I])) {
        if (S.Verbose)
          Diags.Report(Loc, diag::remark_native_source)
              << 0 << Sources[I].Name << FoundInCache << "";
      } else if (lookupFailure(SourceKeys[I], Output)) {
        // Failures are recorded for the compile without a precompiled
        // header.
        if (S.Verbose)
          Diags.Report(Loc, diag::remark_native_source)
              << 0 << Sources[I].Name << FoundInCache << "";
        reportCompileError(Loc, Sources[I], Output);
        Ok = false;
      } else if (tryLock(join(Root, "lock", Keys[I] + ".lock"))) {
        Mine.push_back(I);
      } else {
        Theirs.push_back(I);
      }
    }
    Ok &= runJobs(Loc, Mine, Sources, Paths, Keys, Opts, Objects, Pch, &Retry);

    // The builds of other compilers: wait, then take the result, or build it
    // here if they failed.
    SmallVector<size_t, 8> Again;
    for (size_t I : Theirs) {
      std::string Lock = join(Root, "lock", Keys[I] + ".lock");
      waitForLock(Lock);
      if (lookupObject(Keys[I], Objects[I])) {
        if (S.Verbose)
          Diags.Report(Loc, diag::remark_native_source)
              << 0 << Sources[I].Name << BuiltByOther << "";
      } else if (tryLock(Lock)) {
        Again.push_back(I);
      } else {
        Diags.Report(Loc, diag::err_native_source_locked) << Sources[I].Name;
        Ok = false;
      }
    }
    Ok &= runJobs(Loc, Again, Sources, Paths, Keys, Opts, Objects, Pch,
                  &Retry);
  };
  SmallVector<size_t, 8> All, Retry, Unused;
  for (size_t I = 0; I != N; ++I)
    All.push_back(I);
  Build(All, Retry);
  // Those that did not compile with their precompiled header: without it.
  for (size_t I : Retry) {
    Pch[I].clear();
    Keys[I] = SourceKeys[I];
  }
  Build(Retry, Unused);
  return Ok;
}

std::vector<std::string>
NativeBuildCache::compileOptions(StringRef Options) const {
  std::vector<std::string> Opts = baseOptions(/*Link=*/false);
  llvm::append_range(Opts, splitOptions(Options));
  // -Xnative arguments come last: they add or override anything (4.5).
  llvm::append_range(Opts, S.Extra);
  return Opts;
}

bool NativeBuildCache::buildPrelude(StringRef Prelude,
                                    ArrayRef<std::string> Opts, Object &Out) {
  llvm::TimeTraceScope Trace("NativePrelude");
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  if (Driver.empty())
    return false;
  for (const char *D : {"manifest", "obj", "lock", "tmp", "failed"})
    llvm::sys::fs::create_directories(join(Root, D));
  Hasher H;
  H.add(Identity);
  H.add(keyText(Opts));
  H.add("c++-header+pch");
  H.add(Prelude);
  std::string Key = H.hex();
  std::string Output;
  if (lookupObject(Key, Out, ".pch"))
    return true;
  if (lookupFailure(Key, Output))
    return false;
  std::string Lock = join(Root, "lock", Key + ".lock");
  if (!tryLock(Lock)) {
    waitForLock(Lock);
    if (lookupObject(Key, Out, ".pch"))
      return true;
    if (!tryLock(Lock))
      return false;
  }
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
    JobResult R = runJob(Args, Tmp + ".out", Tmp + ".rsp");
    std::vector<std::string> Deps = readDepfile(Tmp + ".d");
    if (R.Ok) {
      recordObject(Key, Deps, Out);
      Out.Path = join(Root, "obj", Out.Key + ".pch");
      Ok = moveIntoPlace(Tmp + ".pch", Out.Path);
    } else if (R.Started) {
      recordFailure(Key, Deps, R.Output);
    }
  }
  llvm::sys::fs::remove(Tmp + ".h");
  llvm::sys::fs::remove(Tmp + ".d");
  llvm::sys::fs::remove(Tmp + ".pch");
  llvm::sys::fs::remove(Lock);
  return Ok;
}

void NativeBuildCache::prepare(StringRef Prelude) {
  if (Preparing.joinable() || Driver.empty())
    return;
  // Its own cache object: the content hashes it computes are taken over when
  // it is joined.
  auto Mine = std::make_shared<NativeBuildCache>(Diags, S);
  Preparer = Mine;
  Preparing = std::thread([Mine, P = Prelude.str(),
                           Opts = compileOptions("")] {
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

/// The words of the command lines of `clang -###` output (each word in
/// double quotes, backslash escapes), one vector per line.
static std::vector<std::vector<std::string>> parseCommands(StringRef Out) {
  std::vector<std::vector<std::string>> Lines;
  for (StringRef Line : llvm::split(Out, '\n')) {
    Line = Line.trim();
    if (!Line.starts_with("\""))
      continue;
    std::vector<std::string> Words;
    std::string Cur;
    bool In = false;
    for (size_t I = 0; I < Line.size(); ++I) {
      char C = Line[I];
      if (!In) {
        if (C == '"') {
          In = true;
          Cur.clear();
        }
      } else if (C == '\\' && I + 1 < Line.size()) {
        Cur += Line[++I];
      } else if (C == '"') {
        In = false;
        Words.push_back(Cur);
      } else {
        Cur += C;
      }
    }
    Lines.push_back(std::move(Words));
  }
  return Lines;
}

bool NativeBuildCache::minimalLinks() const {
  return nativeTriple(S).isOSBinFormatELF() && !isWindowsHost();
}

bool NativeBuildCache::minimalLinkCommand(ArrayRef<std::string> Opts,
                                          StringRef Object, StringRef Output,
                                          LinkCommand &Out) {
  if (MinimalLink) {
    Out = *MinimalLink;
    return !Out.Args.empty();
  }
  MinimalLink = LinkCommand{{}, 0, 0};
  std::vector<std::string> Args{Driver};
  llvm::append_range(Args, Opts);
  Args.push_back(Object.str());
  Args.push_back("-o");
  Args.push_back(Output.str());
  Args.push_back("-###");
  std::string Tmp =
      join(Root, "tmp",
           "link." + std::to_string(llvm::sys::Process::getProcessId()));
  JobResult R = runJob(Args, Tmp + ".out", Tmp + ".rsp");
  if (!R.Ok)
    return false;
  // The last command is the link; library directories are not searched.
  std::vector<std::vector<std::string>> Lines = parseCommands(R.Output);
  if (Lines.empty())
    return false;
  LinkCommand C{{}, 0, 0};
  bool HaveObject = false, HaveOutput = false;
  for (const std::string &W : Lines.back()) {
    if (StringRef(W).starts_with("-L"))
      continue;
    if (W == Object && !HaveObject) {
      C.ObjectsAt = C.Args.size();
      HaveObject = true;
      continue;
    }
    if (W == Output && !HaveOutput) {
      C.OutputAt = C.Args.size();
      HaveOutput = true;
    }
    C.Args.push_back(W);
  }
  if (!HaveObject || !HaveOutput || C.OutputAt >= C.ObjectsAt)
    return false;
  *MinimalLink = C;
  Out = C;
  return true;
}

std::string NativeBuildCache::buildLibrary(SourceLocation Loc,
                                           ArrayRef<Object> Objects,
                                           StringRef Options, bool Minimal) {
  llvm::TimeTraceScope Trace("NativeLink");
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  if (Driver.empty()) {
    Diags.Report(Loc, diag::err_native_source_no_driver);
    return "";
  }
  Minimal &= minimalLinks();
  std::vector<std::string> Opts = baseOptions(/*Link=*/true);
  if (Minimal)
    Opts.push_back("-nodefaultlibs");
  else
    llvm::append_range(Opts, splitOptions(Options));
  // -Xnative arguments come last: they add or override anything (4.5).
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
  std::string Lock = join(Root, "lock", Key + ".lock");
  for (int Attempt = 0; Attempt < 2; ++Attempt) {
    if (llvm::sys::fs::exists(Lib)) {
      if (S.Verbose)
        Diags.Report(Loc, diag::remark_native_source)
            << 1 << Lib << FoundInCache << "";
      return Lib;
    }
    if (tryLock(Lock))
      break;
    waitForLock(Lock);
  }

  std::string Tmp = join(
      Root, "tmp",
      Key + "." + std::to_string(llvm::sys::Process::getProcessId()));
  std::string TmpLib = Tmp + librarySuffix();
  std::vector<std::string> Args{Driver};
  llvm::append_range(Args, Opts);
  for (const Object &O : Objects)
    Args.push_back(O.Path);
  Args.push_back("-o");
  Args.push_back(TmpLib);
  LinkCommand C{{}, 0, 0};
  if (Minimal && minimalLinkCommand(Opts, Objects[0].Path, TmpLib, C)) {
    // The linker itself, with these objects and this output.
    Args = C.Args;
    Args[C.OutputAt] = TmpLib;
    std::vector<std::string> Paths;
    for (const Object &O : Objects)
      Paths.push_back(O.Path);
    Args.insert(Args.begin() + C.ObjectsAt, Paths.begin(), Paths.end());
  }
  if (S.Verbose)
    Diags.Report(Loc, diag::remark_native_source) << 1 << Lib << Linking << "";
  JobResult R = runJob(Args, Tmp + ".out", Tmp + ".rsp");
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
  llvm::sys::fs::remove(Lock);
  return Ok ? Lib : "";
}

std::string NativeBuildCache::importLibrary(SourceLocation Loc,
                                            StringRef Dll) {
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
  // Code for the MSVC target uses a DLL runtime, the same as the native
  // code: the library imports vcruntime140.dll (/MD) or vcruntime140d.dll
  // (/MDd).
  if (MSVC) {
    bool Release = false, Debug = false;
    for (const llvm::object::ImportDirectoryEntryRef &I :
         Obj->import_directories()) {
      StringRef Name;
      if (I.getName(Name))
        continue;
      Release |= Name.equals_insensitive("vcruntime140.dll");
      Debug |= Name.starts_with_insensitive("vcruntime140d");
    }
    if (!Release && !Debug) {
      Diags.Report(Loc, diag::err_native_msvc_runtime) << 1 << Dll;
      return std::string();
    }
    if (Debug != S.DebugRuntime) {
      Diags.Report(Loc, diag::err_native_msvc_runtime_mixed)
          << 1 << Dll << Debug << S.DebugRuntime;
      return std::string();
    }
  }
  std::vector<llvm::object::COFFShortExport> Exports;
  for (const llvm::object::ExportDirectoryEntryRef &E :
       Obj->export_directories()) {
    StringRef Name;
    uint32_t RVA = 0;
    bool Forwarder = false;
    if (llvm::Error Err = E.getSymbolName(Name))
      return Fail(llvm::toString(std::move(Err)));
    if (llvm::Error Err = E.isForwarder(Forwarder))
      return Fail(llvm::toString(std::move(Err)));
    if (Name.empty())
      continue;
    llvm::object::COFFShortExport X;
    X.Name = Name.str();
    // A data export: it is not in a section of code.
    if (!Forwarder && !E.getExportRVA(RVA)) {
      X.Data = true;
      for (const llvm::object::SectionRef &Sec : Obj->sections()) {
        const llvm::object::coff_section *CS = Obj->getCOFFSection(Sec);
        if (RVA >= CS->VirtualAddress &&
            RVA < CS->VirtualAddress + CS->VirtualSize) {
          X.Data = !(CS->Characteristics & (llvm::COFF::IMAGE_SCN_CNT_CODE |
                                            llvm::COFF::IMAGE_SCN_MEM_EXECUTE));
          break;
        }
      }
    }
    Exports.push_back(std::move(X));
  }
  std::string Tmp = join(
      Root, "tmp",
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
  if (!llvm::sys::fs::exists(Copy)) {
    // Written in a directory of its own, which is then renamed into place
    // (another compiler may make the same one).
    std::string Tmp = join(
        Root, "tmp",
        Hash + "." + std::to_string(llvm::sys::Process::getProcessId()) +
            ".load");
    std::error_code EC = llvm::sys::fs::create_directories(Tmp);
    if (!EC)
      EC = llvm::sys::fs::create_directories(child(Root, "load"));
    if (!EC) {
      llvm::raw_fd_ostream OS(child(Tmp, Name), EC, llvm::sys::fs::OF_None);
      if (!EC) {
        OS << C;
        OS.close();
        EC = OS.error();
      }
    }
    if (EC || llvm::sys::fs::rename(Tmp, Dir)) {
      llvm::sys::fs::remove_directories(Tmp, /*IgnoreErrors=*/true);
      if (!llvm::sys::fs::exists(Copy)) {
        Err = "it cannot be copied into the cache " + Root +
              (EC ? ": " + EC.message() : "");
        return "";
      }
    }
    sweepLoadCopies(Hash);
  }
  // When it was last used: copies used recently are kept.
  std::error_code EC;
  llvm::raw_fd_ostream Used(child(Dir, "used"), EC, llvm::sys::fs::OF_None);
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
