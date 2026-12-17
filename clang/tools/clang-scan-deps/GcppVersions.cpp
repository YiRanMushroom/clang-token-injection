//===- GcppVersions.cpp - The versions of gcpp modules in P1689 -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// recon/spec/behavior.md 4.6. Every compile is one version of one unit for
// one machine (-fmodule-version=native, -fnative-machine); its P1689 names
// carry both:
//
//   version  machine          logical name
//   target   program          m
//   native   native           m@native
//   target   native           m@for-native
//
// rewriteRule renames the P1689 rule of one compile so. writePlan is the plan
// step (-format=gcpp-plan): from the program's compilation database and
// targets.json it works out which compiles native code needs and writes
// plan.json (every compile, the commands of the native side, the native
// libraries' links and each target's load arguments) and plan.d, and cleans
// the native module directory. It writes only build-system-neutral data.
//
//===----------------------------------------------------------------------===//

#include "GcppVersions.h"
#include "clang/Basic/DiagnosticOptions.h"
#include "clang/Basic/GcppPlan.h"
#include "clang/Basic/Version.h"
#include "clang/Driver/Compilation.h"
#include "clang/Driver/Driver.h"
#include "clang/Driver/ToolChain.h"
#include "clang/Driver/Types.h"
#include "clang/Frontend/TextDiagnosticPrinter.h"
#include "clang/Options/OptionUtils.h"
#include "clang/Options/Options.h"
#include "clang/Tooling/CompilationDatabase.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/JSON.h"
#include "llvm/Support/MD5.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/Program.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"
#include <algorithm>
#include <array>
#include <fstream>
#include <functional>
#include <optional>
#include <set>
#include <tuple>

using namespace clang;
using namespace clang::tooling;
using namespace clang::dependencies;

namespace {

enum Version { TargetVersion = 0, NativeVersion = 1 };

struct Import {
  std::string Name;
};

/// What one version of a unit is: whether the unit is in it, and what it
/// imports there.
struct VersionScan {
  bool InBuild = false;
  std::vector<Import> Imports;
};

struct Unit {
  enum Kind { None, Interface, Partition, Implementation };
  std::string Source;
  std::string Module; // with the partition
  std::string Base;   // the primary module
  Kind K = None;
  VersionScan V[2];
  /// The target version for the native machine (the third compile), when it
  /// is needed.
  std::optional<VersionScan> TargetForNative;

  bool has(Version Ver) const {
    return K == None ? Ver == TargetVersion : V[Ver].InBuild;
  }
};


/// One argument of a compile command after the compiler, as the driver's
/// option table reads it (Clang's options): the option, and the words it was
/// written as.
struct DriverArg {
  const llvm::opt::Arg *A;
  std::vector<std::string> Words;
  bool is(options::ID ID) const { return A->getOption().matches(ID); }
  /// For an input, its file name.
  bool isInput() const {
    return A->getOption().getKind() == llvm::opt::Option::InputClass;
  }
  StringRef value() const { return A->getNumValues() ? A->getValue() : ""; }
};

/// The arguments of \p CommandLine after the compiler. \p Args keeps what
/// they point into.
std::vector<DriverArg> driverArgs(const std::vector<std::string> &CommandLine,
                                  llvm::opt::InputArgList &Args) {
  std::vector<const char *> Argv;
  for (size_t I = 1; I < CommandLine.size(); ++I)
    Argv.push_back(CommandLine[I].c_str());
  unsigned MissingIndex, MissingCount;
  Args = getDriverOptTable().ParseArgs(
      Argv, MissingIndex, MissingCount,
      llvm::opt::Visibility(options::ClangOption));
  std::vector<const llvm::opt::Arg *> L(Args.begin(), Args.end());
  std::vector<DriverArg> Out;
  for (size_t K = 0; K != L.size(); ++K) {
    unsigned End = K + 1 < L.size() ? L[K + 1]->getIndex() : Argv.size();
    DriverArg D{L[K], {}};
    for (unsigned W = L[K]->getIndex(); W < End; ++W)
      D.Words.push_back(Argv[W]);
    Out.push_back(std::move(D));
  }
  return Out;
}

/// Whether the command line \p CommandLine (the compiler first) has the
/// option \p ID.
bool hasOption(const std::vector<std::string> &CommandLine, options::ID ID) {
  llvm::opt::InputArgList Args;
  return llvm::any_of(driverArgs(CommandLine, Args),
                      [&](const DriverArg &D) { return D.is(ID); });
}

/// Whether \p D is an output of the build's dependency scanning or
/// dependency files (-M..., CMake's module map), which the plan's commands
/// give themselves.
bool isDependencyArg(const DriverArg &D) {
  return D.is(options::OPT_M_Group) ||
         (D.isInput() && gcpp::isModuleMap(D.value()));
}

/// The command line of a scan of one version: no dependency file and no
/// module map of the build; the native version with -fgcpp-native-build.
std::vector<std::string> scanCommandLine(const std::vector<std::string> &In,
                                         Version Ver, StringRef DepsTarget) {
  std::vector<std::string> Out{In.front()};
  if (Ver == NativeVersion) {
    Out.push_back("-Xclang");
    Out.push_back("-fgcpp-native-build");
  }
  llvm::opt::InputArgList Args;
  for (const DriverArg &D : driverArgs(In, Args))
    if (!isDependencyArg(D))
      llvm::append_range(Out, D.Words);
  // The files the scan read, for the cache.
  Out.push_back("-MD");
  Out.push_back("-MF");
  Out.push_back(DepsTarget.str());
  return Out;
}

/// The files of a make-format dependency output.
std::vector<std::string> parseMakeDeps(StringRef Text) {
  std::vector<std::string> Files;
  size_t Colon = Text.find(": ");
  if (Colon == StringRef::npos)
    return Files;
  Text = Text.substr(Colon + 2);
  std::string Cur;
  for (size_t I = 0; I < Text.size(); ++I) {
    char C = Text[I];
    if (C == '\\' && I + 1 < Text.size()) {
      char N = Text[I + 1];
      if (N == '\n' || N == '\r') {
        ++I;
        continue;
      }
      if (N == ' ' || N == '#' || N == '\\') {
        Cur += N;
        ++I;
        continue;
      }
    }
    if (C == '$' && I + 1 < Text.size() && Text[I + 1] == '$') {
      Cur += '$';
      ++I;
      continue;
    }
    if (C == ' ' || C == '\t' || C == '\n' || C == '\r') {
      if (!Cur.empty())
        Files.push_back(std::move(Cur));
      Cur.clear();
      continue;
    }
    Cur += C;
  }
  if (!Cur.empty())
    Files.push_back(std::move(Cur));
  return Files;
}

std::string modTime(StringRef Path) {
  llvm::sys::fs::file_status S;
  if (llvm::sys::fs::status(Path, S))
    return "";
  return std::to_string(
      S.getLastModificationTime().time_since_epoch().count());
}

class Scanner {
public:
  Scanner(DependencyScanningTool &Tool, StringRef CacheDir,
          llvm::raw_ostream &Errs)
      : Tool(Tool), CacheDir(CacheDir), Errs(Errs) {}

  /// Scans the target version of the unit of \p Cmd for the native machine
  /// (the third compile, 4.6) into U.TargetForNative.
  bool scanTargetForNative(const CompileCommand &Cmd, StringRef CWD, Unit &U,
                           ArrayRef<std::string> NativeFirst,
                           ArrayRef<std::string> NativeLast) {
    CompileCommand N = Cmd;
    N.CommandLine.insert(N.CommandLine.begin() + 1, NativeFirst.begin(),
                         NativeFirst.end());
    llvm::append_range(N.CommandLine, NativeLast);
    Unit T;
    if (!scanVersion(N, CWD, TargetVersion, T))
      return false;
    U.TargetForNative = std::move(T.V[TargetVersion]);
    return true;
  }

  /// The files the scans read (from the cache too).
  const std::set<std::string> &deps() const { return Deps; }

  /// Removes the cached scans this plan did not use (of units no longer in
  /// the build, of older command lines or compilers).
  void prune() {
    if (CacheDir.empty())
      return;
    std::error_code EC;
    std::vector<std::string> Stale;
    for (llvm::sys::fs::directory_iterator It(CacheDir, EC), End;
         !EC && It != End; It.increment(EC))
      if (StringRef(It->path()).ends_with(".json") &&
          !Used.contains(llvm::sys::path::filename(It->path())))
        Stale.push_back(It->path());
    for (const std::string &F : Stale)
      llvm::sys::fs::remove(F);
  }

  /// Scans both versions of the unit of \p Cmd. The native version is
  /// compiled for the native machine (4.6): its scan has \p NativeFirst
  /// after the compiler and \p NativeLast at the end (-fnative-machine, the
  /// native target, the target's native compile options).
  bool scan(const CompileCommand &Cmd, StringRef CWD, Unit &U,
            ArrayRef<std::string> NativeFirst = {},
            ArrayRef<std::string> NativeLast = {}) {
    U.Source = Cmd.Filename;
    CompileCommand N = Cmd;
    N.CommandLine.insert(N.CommandLine.begin() + 1, NativeFirst.begin(),
                         NativeFirst.end());
    llvm::append_range(N.CommandLine, NativeLast);
    if (!scanVersion(Cmd, CWD, TargetVersion, U) ||
        !scanVersion(N, CWD, NativeVersion, U))
      return false;
    for (Version Ver : {TargetVersion, NativeVersion})
      if (U.V[Ver].InBuild && U.K == Unit::None) {
        // Only units with a module declaration are in a version.
        U.V[Ver].InBuild = false;
      }
    return true;
  }

private:
  bool scanVersion(const CompileCommand &Cmd, StringRef CWD, Version Ver,
                   Unit &U) {
    std::string Key;
    {
      // The scanner's own version: another compiler may scan differently.
      llvm::MD5 H;
      H.update(getClangFullRepositoryVersion());
      H.update(StringRef("\0", 1));
      H.update(CWD);
      for (const std::string &A : Cmd.CommandLine) {
        H.update(A);
        H.update(StringRef("\0", 1));
      }
      H.update(Ver == NativeVersion ? "N" : "T");
      llvm::MD5::MD5Result R;
      H.final(R);
      Key = R.digest().str().str();
    }
    SmallString<256> CacheFile(CacheDir);
    llvm::sys::path::append(CacheFile, Key + ".json");
    Used.insert(Key + ".json");
    if (!CacheDir.empty() && readCache(CacheFile, Ver, U))
      return true;

    CompileCommand C = Cmd;
    C.CommandLine = scanCommandLine(Cmd.CommandLine, Ver, "gcpp-scan.d");
    std::string MakeOut, MakePath, DiagText;
    llvm::raw_string_ostream DiagOS(DiagText);
    DiagnosticOptions DiagOpts;
    DiagOpts.ShowCarets = false;
    TextDiagnosticPrinter Diags(DiagOS, DiagOpts);
    std::optional<P1689Rule> R =
        Tool.getP1689ModuleDependencyFile(C, CWD, MakeOut, MakePath, Diags);
    if (!R) {
      Errs << "Error while scanning dependencies for " << Cmd.Filename
           << (Ver == NativeVersion ? " (native version)" : "") << ":\n"
           << DiagText;
      return false;
    }
    VersionScan &S = U.V[Ver];
    // A unit outside this version's build names its module too; it is not
    // in the version.
    if (R->Provides) {
      if (U.Module.empty() || !R->Provides->OutsideBuild) {
        U.Module = R->Provides->ModuleName;
        U.K = StringRef(U.Module).contains(':') ? Unit::Partition
                                                 : Unit::Interface;
      }
      S.InBuild = !R->Provides->OutsideBuild;
    }
    for (const P1689ModuleInfo &M : R->Requires) {
      if (M.ImplementationOf) {
        if (U.Module.empty() || !M.OutsideBuild) {
          U.Module = M.ModuleName;
          U.K = Unit::Implementation;
        }
        S.InBuild = !M.OutsideBuild;
        continue;
      }
      S.Imports.push_back({M.ModuleName});
    }
    U.Base = StringRef(U.Module).split(':').first.str();
    std::vector<std::string> Read = parseMakeDeps(MakeOut);
    Deps.insert(Read.begin(), Read.end());
    if (!CacheDir.empty())
      writeCache(CacheFile, Ver, U, Read);
    return true;
  }

  bool readCache(StringRef File, Version Ver, Unit &U) {
    auto Buf = llvm::MemoryBuffer::getFile(File);
    if (!Buf)
      return false;
    llvm::Expected<llvm::json::Value> V = llvm::json::parse((*Buf)->getBuffer());
    if (!V) {
      llvm::consumeError(V.takeError());
      return false;
    }
    const llvm::json::Object *O = V->getAsObject();
    if (!O)
      return false;
    if (const llvm::json::Array *Read = O->getArray("deps"))
      for (const llvm::json::Value &D : *Read) {
        const llvm::json::Array *P = D.getAsArray();
        if (!P || P->size() != 2)
          return false;
        auto Path = (*P)[0].getAsString(), Time = (*P)[1].getAsString();
        if (!Path || !Time || modTime(*Path) != *Time)
          return false;
        Deps.insert(Path->str());
      }
    VersionScan &S = U.V[Ver];
    S.InBuild = O->getBoolean("inbuild").value_or(false);
    if (auto M = O->getString("module"); M && !M->empty()) {
      U.Module = M->str();
      U.Base = M->split(':').first.str();
      U.K = static_cast<Unit::Kind>(O->getInteger("kind").value_or(0));
    }
    if (const llvm::json::Array *Is = O->getArray("imports"))
      for (const llvm::json::Value &I : *Is) {
        std::optional<StringRef> N = I.getAsString();
        if (!N)
          return false;
        S.Imports.push_back({N->str()});
      }
    return true;
  }

  void writeCache(StringRef File, Version Ver, const Unit &U,
                  const std::vector<std::string> &Deps) {
    llvm::json::Array DepsA, ImportsA;
    for (const std::string &D : Deps)
      DepsA.push_back(llvm::json::Array{D, modTime(D)});
    const VersionScan &S = U.V[Ver];
    for (const Import &I : S.Imports)
      ImportsA.push_back(I.Name);
    llvm::json::Object O{{"deps", std::move(DepsA)},
                         {"inbuild", S.InBuild},
                         {"module", S.InBuild ? U.Module : std::string()},
                         {"kind", S.InBuild ? static_cast<int64_t>(U.K) : 0},
                         {"imports", std::move(ImportsA)}};
    llvm::sys::fs::create_directories(llvm::sys::path::parent_path(File));
    // A cache entry: a failed write only means a rescan next time.
    llvm::consumeError(llvm::writeToOutput(File, [&](raw_ostream &OS) {
      OS << llvm::json::Value(std::move(O));
      return llvm::Error::success();
    }));
  }

  DependencyScanningTool &Tool;
  std::string CacheDir;
  llvm::raw_ostream &Errs;
  llvm::StringSet<> Used;
  std::set<std::string> Deps;
};

/// The value of the last option \p ID of the command line \p CommandLine
/// (the compiler first).
std::optional<std::string>
lastValue(const std::vector<std::string> &CommandLine, options::ID ID) {
  std::optional<std::string> V;
  llvm::opt::InputArgList Args;
  for (const DriverArg &D : driverArgs(CommandLine, Args))
    if (D.is(ID))
      V = D.value().str();
  return V;
}

/// The version and machine of a compile command (spec 4.6).
void versionOf(const std::vector<std::string> &CommandLine, bool &NativeVersion,
               bool &NativeMachine) {
  NativeVersion =
      lastValue(CommandLine, options::OPT_fmodule_version_EQ) == "native";
  NativeMachine = hasOption(CommandLine, options::OPT_fnative_machine);
}

/// The logical name an import of \p Name requires in a compile of version
/// \p NV for machine \p NM, from a unit of module \p Own. An import gives
/// the target version (4.5: there is no `native import`, which the compile
/// diagnoses), so `m@native` is never required; a partition of the
/// importer's own module is of the importer's version.
std::string requiredName(StringRef Name, StringRef Own, bool NV, bool NM) {
  if (gcpp::isStdModule(Name))
    return Name.str();
  StringRef Base = Name.split(':').first;
  bool IV = Name.contains(':') && Base == Own.split(':').first && NV;
  return (Name + gcpp::nameSuffix(IV, NM)).str();
}

std::string jsonQuoted(StringRef S) {
  std::string Out;
  llvm::raw_string_ostream OS(Out);
  OS << llvm::json::Value(S.str());
  return Out;
}

/// Writes \p Text to \p Path unless the file already has it. Returns false
/// on errors (diagnosed to \p Errs).
bool writeIfChanged(StringRef Path, StringRef Text, llvm::raw_ostream &Errs) {
  if (auto B = llvm::MemoryBuffer::getFile(Path, /*IsText=*/false,
                                           /*RequiresNullTerminator=*/false))
    if ((*B)->getBuffer() == Text)
      return true;
  llvm::sys::fs::create_directories(llvm::sys::path::parent_path(Path));
  if (llvm::Error E = llvm::writeToOutput(Path, [&](raw_ostream &OS) {
        OS << Text;
        return llvm::Error::success();
      })) {
    Errs << "cannot write '" << Path << "': " << llvm::toString(std::move(E))
         << "\n";
    return false;
  }
  return true;
}

/// One of the three compiles of a unit, in the plan's order.
struct Variant {
  bool NV, NM;
  StringRef Suffix; // of the object and module file
};
const Variant Variants[3] = {{false, false, ""},
                             {true, true, "n"},
                             {false, true, "fn"}};

/// Whether \p D loads native code (4.6: what a target's `load` list holds,
/// directly or in a load file under \p LoadDir, or names that file), which
/// the plan step writes itself.
bool isLoadArg(const DriverArg &D, StringRef LoadDir, StringRef Directory) {
  auto InLoadDir = [&](StringRef F) {
    return StringRef(gcpp::planFile(F, Directory)).starts_with(LoadDir);
  };
  if (D.isInput())
    return D.value().starts_with("@") && InLoadDir(D.value().drop_front());
  // The load file as a dependency of the compile (the CMake package): the
  // plan step writes it, so its scans and compiles do not depend on it.
  if (D.is(options::OPT_Xclang)) {
    bool Load = false;
    forEachOption(D.value().str(), llvm::opt::Visibility(options::CC1Option),
                  [&](const llvm::opt::Arg &A, ArrayRef<std::string>) {
                    if (A.getOption().matches(options::OPT_fdepfile_entry))
                      Load = InLoadDir(A.getValue());
                  });
    return Load;
  }
  return D.is(options::OPT_fnative_macro_lib_EQ) ||
         D.is(options::OPT_fnative_module_dir_EQ) ||
         D.is(options::OPT_fnative_module_file_EQ) ||
         D.is(options::OPT_fnative_library_dir_EQ);
}

/// The entry's arguments that a compile the plan writes keeps: not its
/// outputs, dependency file, module map or load arguments. \p Object is set
/// to the object path given with -o, absolute. With \p DropInput, the input
/// file and -c are dropped too.
std::vector<std::string> keptArgs(const CompileCommand &C, StringRef LoadDir,
                                  bool DropInput, std::string &Object) {
  std::vector<std::string> Out;
  std::string Input = gcpp::planFile(C.Filename, C.Directory);
  llvm::opt::InputArgList Args;
  for (const DriverArg &D : driverArgs(C.CommandLine, Args)) {
    if (D.is(options::OPT_o)) {
      Object = gcpp::planFile(D.value(), C.Directory);
      continue;
    }
    // The generated view is the program compile's (GCPP_PRINT_GENERATED).
    if (isDependencyArg(D) || D.is(options::OPT_fmodule_output) ||
        D.is(options::OPT_fmodule_output_EQ) ||
        D.is(options::OPT_fprint_generated_EQ) ||
        isLoadArg(D, LoadDir, C.Directory))
      continue;
    if (DropInput &&
        (D.is(options::OPT_c) ||
         (D.isInput() && gcpp::planFile(D.value(), C.Directory) == Input)))
      continue;
    llvm::append_range(Out, D.Words);
  }
  return Out;
}

/// The target and sysroot options of an entry: what the native options are
/// derived from (4.5), for the plan's links and the driver queries.
std::vector<std::string> targetFlags(const CompileCommand &C) {
  std::vector<std::string> Out;
  llvm::opt::InputArgList Args;
  for (const DriverArg &D : driverArgs(C.CommandLine, Args))
    if (llvm::any_of(
            std::initializer_list<options::ID>{
                options::OPT_target, options::OPT__sysroot_EQ,
                options::OPT_isysroot, options::OPT_gcc_toolchain,
                options::OPT_gcc_install_dir_EQ, options::OPT_config,
                options::OPT_m16, options::OPT_m32, options::OPT_m64,
                options::OPT_mx32, options::OPT_arch,
                options::OPT_fnative_target_EQ, options::OPT_stdlib_EQ,
                options::OPT_Xnative},
            [&](options::ID ID) { return D.is(ID); }))
      llvm::append_range(Out, D.Words);
  return Out;
}

/// What the driver \p Compiler says for the options \p Args, asked in this
/// process (the compilation is built, nothing is run): its effective triple
/// (-print-effective-triple) and, for \p FileName, the file it finds by that
/// name (-print-file-name=). Nothing on errors.
struct DriverAnswer {
  std::string Triple, File;
  /// The C++ standard library is libc++ (else libstdc++ or MSVC's).
  bool Libcxx = false;
  /// The system include directories of the compile (-internal-isystem).
  std::vector<std::string> SystemIncludes;
};
std::optional<DriverAnswer> askDriver(StringRef Compiler,
                                      const std::vector<std::string> &Args,
                                      StringRef FileName = {}) {
  std::string Program = Compiler.str();
  if (!llvm::sys::path::has_parent_path(Program))
    if (llvm::ErrorOr<std::string> P = llvm::sys::findProgramByName(Program))
      Program = *P;
  // As clang_main: the target and mode of a prefixed name (x86_64-w64-
  // mingw32-clang++) before the arguments, which may override them.
  driver::ParsedClangName TM =
      driver::ToolChain::getTargetAndModeFromProgramName(Program);
  std::vector<std::string> Words{Program};
  if (TM.TargetIsValid) {
    Words.push_back("-target");
    Words.push_back(TM.TargetPrefix);
  }
  if (TM.DriverMode)
    Words.push_back(TM.DriverMode);
  llvm::append_range(Words, Args);
  // An input, which is not read.
  for (const char *A : {"-fsyntax-only", "-x", "c++", "-"})
    Words.push_back(A);
  std::vector<const char *> Argv;
  for (const std::string &W : Words)
    Argv.push_back(W.c_str());
  DiagnosticOptions DiagOpts;
  DiagnosticsEngine Diags(DiagnosticIDs::create(), DiagOpts,
                          new IgnoringDiagConsumer());
  driver::Driver D(Program, llvm::sys::getDefaultTargetTriple(), Diags);
  D.setTargetAndMode(TM);
  std::unique_ptr<driver::Compilation> C(D.BuildCompilation(Argv));
  if (!C || C->containsError() || Diags.hasErrorOccurred())
    return std::nullopt;
  const driver::ToolChain &TC = C->getDefaultToolChain();
  DriverAnswer A;
  A.Triple = TC.ComputeEffectiveClangTriple(C->getArgs());
  if (!FileName.empty())
    A.File = D.GetFilePath(FileName, TC);
  A.Libcxx = TC.GetCXXStdlibType(C->getArgs()) == driver::ToolChain::CST_Libcxx;
  for (const driver::Command &J : C->getJobs()) {
    const llvm::opt::ArgStringList &JA = J.getArguments();
    for (size_t I = 0; I + 1 < JA.size(); ++I)
      if (StringRef(JA[I]) == "-internal-isystem")
        A.SystemIncludes.push_back(JA[I + 1]);
  }
  return A;
}

/// The MSVC STL's module manifest: modules/modules.json beside its include
/// directory, one of \p A's system include directories, whose library is
/// microsoft/STL; its "module-sources" are the interfaces (std.ixx,
/// std.compat.ixx), named by the module. Empty if there is none.
std::string msvcStdModuleSource(const DriverAnswer &A, StringRef Name) {
  for (const std::string &Inc : A.SystemIncludes) {
    SmallString<256> Json(llvm::sys::path::parent_path(Inc));
    llvm::sys::path::append(Json, "modules", "modules.json");
    auto Buf = llvm::MemoryBuffer::getFile(Json);
    if (!Buf)
      continue;
    llvm::Expected<llvm::json::Value> J =
        llvm::json::parse((*Buf)->getBuffer());
    if (!J) {
      llvm::consumeError(J.takeError());
      continue;
    }
    const llvm::json::Object *Root = J->getAsObject();
    if (!Root || Root->getString("library") != "microsoft/STL")
      continue;
    if (const llvm::json::Array *Ss = Root->getArray("module-sources"))
      for (const llvm::json::Value &SV : *Ss)
        if (auto S = SV.getAsString();
            S && llvm::sys::path::stem(*S) == Name)
          return gcpp::planFile(*S, llvm::sys::path::parent_path(Json));
  }
  return "";
}

/// The source of the standard library module \p Name (std, std.compat) of
/// the compiles with \p Compiler and \p Args: from the library's module
/// manifest (libc++.modules.json, libstdc++.modules.json, the MSVC STL's
/// modules.json), as CMake's import std finds it. Empty, with \p Why, if
/// there is none. \p Flags: options its compile needs (the MSVC STL's
/// interfaces are not in a system directory, so the warnings Clang gives
/// for a module named std and for its #includes are not suppressed).
std::string stdModuleSource(StringRef Compiler,
                            const std::vector<std::string> &Args,
                            StringRef Name, std::string &Why,
                            std::vector<std::string> &Flags) {
  std::optional<DriverAnswer> A =
      askDriver(Compiler, Args, "libc++.modules.json");
  if (A && !A->Libcxx)
    A = askDriver(Compiler, Args, "libstdc++.modules.json");
  // No manifest of libc++ or libstdc++ (the driver says libc++ for an MSVC
  // target too, when that is its default): the MSVC STL's.
  if (A && !llvm::sys::path::is_absolute(A->File)) {
    std::string Source = msvcStdModuleSource(*A, Name);
    if (!Source.empty()) {
      Flags = {"-Wno-reserved-module-identifier",
               "-Wno-include-angled-in-module-purview"};
      return Source;
    }
  }
  if (!A || !llvm::sys::path::is_absolute(A->File)) {
    Why = "the standard library has no module manifest";
    return "";
  }
  auto Buf = llvm::MemoryBuffer::getFile(A->File);
  if (!Buf) {
    Why = "cannot read " + A->File;
    return "";
  }
  llvm::Expected<llvm::json::Value> J = llvm::json::parse((*Buf)->getBuffer());
  const llvm::json::Object *Root = J ? J->getAsObject() : nullptr;
  const llvm::json::Array *Ms = Root ? Root->getArray("modules") : nullptr;
  if (!J)
    llvm::consumeError(J.takeError());
  for (const llvm::json::Value &MV : Ms ? *Ms : llvm::json::Array()) {
    const llvm::json::Object *M = MV.getAsObject();
    auto N = M ? M->getString("logical-name") : std::nullopt;
    auto Src = M ? M->getString("source-path") : std::nullopt;
    if (N && Src && *N == Name)
      return gcpp::planFile(*Src, llvm::sys::path::parent_path(A->File));
  }
  Why = A->File + " has no module '" + Name.str() + "'";
  return "";
}

/// The directory of the C++ runtime this process runs with, if found: the
/// file mapped for \p Library (a soname, such as libstdc++.so.6) is named by
/// its version (libstdc++.so.6.0.33).
std::string ownRuntimeDir(StringRef Library) {
#if defined(__linux__)
  std::ifstream Maps("/proc/self/maps");
  std::string Line;
  while (std::getline(Maps, Line)) {
    size_t Slash = Line.find('/');
    if (Slash == std::string::npos)
      continue;
    StringRef Path = StringRef(Line).substr(Slash).trim();
    StringRef Name = llvm::sys::path::filename(Path);
    if (Name.consume_front(Library) &&
        (Name.empty() || Name.starts_with("."))) {
      SmallString<256> Real;
      if (!llvm::sys::fs::real_path(llvm::sys::path::parent_path(Path), Real))
        return std::string(Real);
    }
  }
#endif
  (void)Library;
  return "";
}

struct TargetDesc {
  struct Item {
    std::string Str;    // a file or a flag
    std::string Target; // or a project target
  };
  std::string Name, Kind;
  std::vector<std::pair<std::string, std::string>>
      Sources; // file or "", object
  std::vector<std::string> Links, Link;
  std::optional<std::string> File;
  std::vector<std::string> NativeCompileOptions;
  std::vector<Item> NativeLink;
  std::vector<std::string> NativeLinkOptions;
  std::vector<std::pair<std::string, std::string>> Imported; // name, source
};

bool stringList(const llvm::json::Object &O, StringRef Key,
                std::vector<std::string> &Out) {
  const llvm::json::Array *A = O.getArray(Key);
  if (!A)
    return false;
  for (const llvm::json::Value &V : *A) {
    std::optional<StringRef> S = V.getAsString();
    if (!S)
      return false;
    // A generator expression of the build that gave nothing.
    if (!S->empty())
      Out.push_back(S->str());
  }
  return true;
}

/// A compiler driver that runs clang (em++), from targets.json's
/// "compiler": its commands are read as the clang's, with the flags it adds.
struct CompilerWrapper {
  std::string Wrapper, Driver;
  std::vector<std::string> Arguments;
};

/// Reads targets.json (4.6). Returns false on errors (diagnosed).
bool readTargets(StringRef Path, std::vector<TargetDesc> &Targets,
                 CompilerWrapper &Wrap, llvm::raw_ostream &Errs) {
  auto Buf = llvm::MemoryBuffer::getFile(Path);
  if (!Buf) {
    Errs << "cannot read '" << Path << "'\n";
    return false;
  }
  llvm::Expected<llvm::json::Value> V = llvm::json::parse((*Buf)->getBuffer());
  if (!V) {
    Errs << "'" << Path << "': " << llvm::toString(V.takeError()) << "\n";
    return false;
  }
  auto Bad = [&](StringRef What) {
    Errs << "'" << Path << "': " << What << "\n";
    return false;
  };
  // The paths of targets.json are absolute (4.6).
  auto Relative = [](StringRef P) { return !llvm::sys::path::is_absolute(P); };
  const llvm::json::Object *Root = V->getAsObject();
  if (!Root || Root->getInteger("version") != 1)
    return Bad("not a targets.json of version 1");
  if (const llvm::json::Object *W = Root->getObject("compiler")) {
    auto Wr = W->getString("wrapper");
    auto Dr = W->getString("driver");
    if (!Wr || !Dr || Relative(*Wr) || Relative(*Dr) ||
        !stringList(*W, "arguments", Wrap.Arguments))
      return Bad("a \"compiler\" without an absolute \"wrapper\" and "
                 "\"driver\" and a list of \"arguments\"");
    Wrap.Wrapper = Wr->str();
    Wrap.Driver = Dr->str();
  }
  const llvm::json::Array *Ts = Root->getArray("targets");
  if (!Ts)
    return Bad("no \"targets\"");
  llvm::StringSet<> Names;
  for (const llvm::json::Value &TV : *Ts) {
    const llvm::json::Object *T = TV.getAsObject();
    if (!T)
      return Bad("a target is not an object");
    TargetDesc D;
    D.Name = T->getString("name").value_or("").str();
    D.Kind = T->getString("kind").value_or("").str();
    if (D.Name.empty() || !Names.insert(D.Name).second)
      return Bad("a target without a unique \"name\"");
    if (!llvm::is_contained({"executable", "shared", "static", "object",
                             "interface"},
                            D.Kind))
      return Bad("target '" + D.Name + "': unknown \"kind\"");
    const llvm::json::Array *Ss = T->getArray("sources");
    if (!Ss)
      return Bad("target '" + D.Name + "': no \"sources\"");
    for (const llvm::json::Value &SV : *Ss) {
      const llvm::json::Object *S = SV.getAsObject();
      auto Ob = S ? S->getString("object") : std::nullopt;
      if (!Ob)
        return Bad("target '" + D.Name + "': a source without \"object\"");
      auto F = S->getString("file");
      if (Relative(*Ob) || (F && Relative(*F)))
        return Bad("target '" + D.Name + "': a source path is not absolute: '" +
                   (Relative(*Ob) ? *Ob : *F).str() + "'");
      D.Sources.push_back(
          {F ? gcpp::planFile(*F, "/") : "", gcpp::planFile(*Ob, "/")});
    }
    if (!stringList(*T, "links", D.Links) || !stringList(*T, "link", D.Link) ||
        !stringList(*T, "native-compile-options", D.NativeCompileOptions) ||
        !stringList(*T, "native-link-options", D.NativeLinkOptions))
      return Bad("target '" + D.Name + "': a list is missing or not of strings");
    if (auto F = T->getString("file")) {
      if (Relative(*F))
        return Bad("target '" + D.Name + "': \"file\" is not absolute: '" +
                   F->str() + "'");
      D.File = F->str();
    } else if (D.Kind == "static" || D.Kind == "shared") {
      return Bad("target '" + D.Name + "': a " + D.Kind +
                 " target without \"file\"");
    }
    const llvm::json::Array *NL = T->getArray("native-link");
    if (!NL)
      return Bad("target '" + D.Name + "': no \"native-link\"");
    for (const llvm::json::Value &IV : *NL) {
      if (auto S = IV.getAsString()) {
        // A generator expression of the build that gave nothing.
        if (!S->empty())
          D.NativeLink.push_back({S->str(), ""});
      } else if (auto *O = IV.getAsObject(); O && O->getString("target"))
        D.NativeLink.push_back({"", O->getString("target")->str()});
      else
        return Bad("target '" + D.Name + "': a \"native-link\" item is neither "
                   "a string nor {\"target\": ...}");
    }
    const llvm::json::Array *IM = T->getArray("imported-modules");
    if (!IM)
      return Bad("target '" + D.Name + "': no \"imported-modules\"");
    for (const llvm::json::Value &MV : *IM) {
      const llvm::json::Object *M = MV.getAsObject();
      auto N = M ? M->getString("name") : std::nullopt;
      auto S = M ? M->getString("source") : std::nullopt;
      if (!N || !S)
        return Bad("target '" + D.Name + "': an imported module without name "
                   "and source");
      if (Relative(*S))
        return Bad("target '" + D.Name + "': imported module '" + N->str() +
                   "': \"source\" is not absolute: '" + S->str() + "'");
      D.Imported.push_back({N->str(), gcpp::planFile(*S, "/")});
    }
    Targets.push_back(std::move(D));
  }
  for (const TargetDesc &D : Targets) {
    for (const std::string &L : D.Links)
      if (!Names.contains(L))
        return Bad("target '" + D.Name + "' links '" + L +
                   "', which is not in the file");
    for (const TargetDesc::Item &I : D.NativeLink)
      if (!I.Target.empty() && !Names.contains(I.Target))
        return Bad("target '" + D.Name + "': native-link target '" + I.Target +
                   "' is not in the file");
  }
  return true;
}

/// A compile, an imported module's compile or a link of the plan.
struct Action {
  std::vector<std::string> Command, Inputs, Outputs;
  /// The native libraries a second or third compile may load (4.6 `order`):
  /// built before it; only those its depfile lists rerun it.
  std::optional<std::vector<std::string>> Order;
  std::string Depfile;
};

/// A compile of the plan.
struct PlannedCompile {
  std::string File;
  const Variant *V;
  bool Needed = false;
  std::optional<std::string> Provides;
  std::vector<std::string> Requires;
  std::vector<std::string> Command; // the first compile's
  Action A;                         // the second and third compiles'
};

struct PlannedImport {
  std::string Name, Source, Output;
  std::vector<std::string> Requires;
  /// Options of its compiles (stdModuleSource).
  std::vector<std::string> Flags;
  Action A;
};

struct PlannedLink {
  std::string Target, Kind;
  Action A;
};

/// plan.json's JSON writer (4.6): two-space indentation, one key per line,
/// arrays of strings on one line.
class PlanWriter {
public:
  std::string Text;
  void open(char C) {
    Text += C;
    ++Depth;
    First.push_back(true);
  }
  /// An empty object or array closes on its line: {} or [].
  void close(char C) {
    --Depth;
    if (!First.back())
      Text += "\n" + std::string(2 * Depth, ' ');
    First.pop_back();
    Text += C;
  }
  void key(StringRef K) {
    sep();
    Text += jsonQuoted(K) + ": ";
  }
  void item() { sep(); }
  void str(StringRef S) { Text += jsonQuoted(S); }
  void raw(StringRef S) { Text += S.str(); }
  void list(const std::vector<std::string> &L) {
    Text += "[";
    for (size_t I = 0; I != L.size(); ++I)
      Text += (I ? ", " : "") + jsonQuoted(L[I]);
    Text += "]";
  }
  void field(StringRef K, StringRef S) { key(K); str(S); }
  void field(StringRef K, const std::vector<std::string> &L) { key(K); list(L); }
  void action(const Action &A) {
    field("command", A.Command);
    field("inputs", A.Inputs);
    if (A.Order)
      field("order", *A.Order);
    field("outputs", A.Outputs);
    if (!A.Depfile.empty())
      field("depfile", A.Depfile);
  }

private:
  void sep() {
    Text += First.back() ? "\n" : ",\n";
    First.back() = false;
    Text += std::string(2 * Depth, ' ');
  }
  unsigned Depth = 0;
  std::vector<bool> First{true};
};

std::string makeEscape(StringRef Path) {
  std::string S;
  for (char C : Path) {
    if (C == ' ' || C == '#')
      S += '\\';
    else if (C == '$')
      S += '$';
    S += C;
  }
  return S;
}

void appendUnique(std::vector<std::string> &V, const std::string &S) {
  if (!llvm::is_contained(V, S))
    V.push_back(S);
}

} // namespace

bool gcpp::rewriteRule(const CompileCommand &Command, StringRef CWD,
                       P1689Rule &Rule, llvm::raw_ostream &Errs) {
  (void)CWD;
  (void)Errs;
  const std::vector<std::string> &Args = Command.CommandLine;
  bool NV, NM;
  versionOf(Args, NV, NM);
  std::string Own;
  if (Rule.Provides)
    Own = Rule.Provides->ModuleName;
  for (const P1689ModuleInfo &M : Rule.Requires)
    if (M.ImplementationOf)
      Own = M.ModuleName;
  if (Rule.Provides && !gcpp::isStdModule(Rule.Provides->ModuleName))
    Rule.Provides->ModuleName += gcpp::nameSuffix(NV, NM).str();
  for (P1689ModuleInfo &M : Rule.Requires) {
    if (M.ImplementationOf) {
      if (!gcpp::isStdModule(M.ModuleName))
        M.ModuleName += gcpp::nameSuffix(NV, NM).str();
      continue;
    }
    M.ModuleName = requiredName(M.ModuleName, Own, NV, NM);
  }
  return true;
}

bool gcpp::writePlan(DependencyScanningTool &Tool,
                     ArrayRef<CompileCommand> Commands, StringRef DatabasePath,
                     StringRef TargetsPath, StringRef DirArg,
                     llvm::raw_ostream &Errs) {
  if (DatabasePath.empty() || TargetsPath.empty() || DirArg.empty()) {
    Errs << "-format=gcpp-plan needs -compilation-database=, -gcpp-targets= "
            "and -gcpp-dir=\n";
    return false;
  }
  SmallString<256> CWD;
  llvm::sys::fs::current_path(CWD);
  std::string Dir = gcpp::planFile(DirArg, CWD);
  auto In = [&](StringRef Sub) { return Dir + "/" + Sub.str(); };
  std::string LoadDir = In("load/");

  std::vector<TargetDesc> Targets;
  CompilerWrapper Wrap;
  if (!readTargets(TargetsPath, Targets, Wrap, Errs))
    return false;
  // The commands of a compiler driver that runs clang, as the clang's: its
  // options are the program's, as the driver passes them on (4.5).
  std::vector<CompileCommand> Read(Commands.begin(), Commands.end());
  if (!Wrap.Wrapper.empty()) {
    std::string W = gcpp::planFile(Wrap.Wrapper, "");
    for (CompileCommand &C : Read)
      if (!C.CommandLine.empty() &&
          gcpp::planFile(C.CommandLine.front(), C.Directory) == W) {
        std::vector<std::string> L{Wrap.Driver};
        llvm::append_range(L, Wrap.Arguments);
        L.insert(L.end(), C.CommandLine.begin() + 1, C.CommandLine.end());
        C.CommandLine = std::move(L);
      }
  }
  Commands = Read;
  llvm::StringMap<size_t> TargetIndex;
  for (size_t T = 0; T != Targets.size(); ++T)
    TargetIndex[Targets[T].Name] = T;

  // The database entry of each unit: the one with its object, and its file
  // when targets.json gives one (4.6).
  std::vector<CompileCommand> All;
  for (const CompileCommand &C : Commands)
    if (!hasOption(C.CommandLine, options::OPT_fmodule_version_EQ) &&
        !hasOption(C.CommandLine, options::OPT_fnative_machine))
      All.push_back(C);
  auto EntryObject = [](const CompileCommand &C) {
    if (!C.Output.empty())
      return gcpp::planFile(C.Output, C.Directory);
    std::string Object;
    keptArgs(C, "", false, Object);
    return Object;
  };
  llvm::StringMap<std::vector<const CompileCommand *>> ByObject;
  for (const CompileCommand &C : All)
    ByObject[EntryObject(C)].push_back(&C);
  std::vector<CompileCommand> Cmds;
  std::vector<size_t> TargetOf;
  for (size_t T = 0; T != Targets.size(); ++T)
    for (const auto &[File, Object] : Targets[T].Sources) {
      const CompileCommand *Found = nullptr;
      auto It = ByObject.find(Object);
      if (It != ByObject.end())
        for (const CompileCommand *C : It->second)
          if (File.empty() ||
              gcpp::planFile(C->Filename, C->Directory) == File) {
            Found = C;
            break;
          }
      if (!Found) {
        Errs << "target '" << Targets[T].Name << "': no entry with object "
             << Object;
        if (!File.empty())
          Errs << " for " << File;
        Errs << " in '" << DatabasePath << "'\n";
        return false;
      }
      Cmds.push_back(*Found);
      TargetOf.push_back(T);
    }

  for (StringRef Sub : {"native", "native-modules", "imported"})
    llvm::sys::fs::create_directories(In(Sub));

  // Scans, cached (4.6), without the load arguments: the native libraries
  // may not exist yet.
  Scanner S(Tool, In("scan-cache"), Errs);
  auto ForScan = [&](CompileCommand C) {
    std::vector<std::string> Words{C.CommandLine.front()};
    llvm::opt::InputArgList Args;
    for (const DriverArg &D : driverArgs(C.CommandLine, Args))
      if (!isLoadArg(D, LoadDir, C.Directory))
        llvm::append_range(Words, D.Words);
    C.CommandLine = std::move(Words);
    return C;
  };

  // The machines (4.6, Cross builds), and the runtime native code is
  // compiled against.
  bool Cross = false;
  llvm::Triple NativeTriple(llvm::sys::getProcessTriple());
  std::vector<std::string> RuntimePath;
  // The native target of the build, given with -fnative-target= on the
  // compiles of the targets that use gcpp. Every native-machine command gets
  // it: a target that does not use gcpp (a native copy) has none of its own.
  std::string NativeTargetArg;
  auto AddNativeTarget = [&](std::vector<std::string> &V,
                             const CompileCommand &Cmd) {
    if (NativeTargetArg.empty() ||
        hasOption(Cmd.CommandLine, options::OPT_fnative_target_EQ))
      return;
    V.push_back(NativeTargetArg);
  };
  if (!Cmds.empty()) {
    // Each distinct set of target options is asked: compiles of targets
    // that do not use gcpp may lack -fnative-target= (GCPP_NATIVE_TARGET).
    // The first set whose triple changes with -fnative-machine decides,
    // else the first.
    std::vector<std::string> F;
    std::set<std::vector<std::string>> Asked;
    // Sets that name the native target (-fnative-target=) are asked first.
    std::vector<const CompileCommand *> Order;
    for (const CompileCommand &Cmd : Cmds)
      Order.push_back(&Cmd);
    std::stable_partition(
        Order.begin(), Order.end(), [](const CompileCommand *C) {
          return hasOption(C->CommandLine, options::OPT_fnative_target_EQ);
        });
    for (const CompileCommand *CmdP : Order) {
      const CompileCommand &Cmd = *CmdP;
      std::vector<std::string> G = targetFlags(Cmd);
      if (!Asked.insert(G).second)
        continue;
      std::vector<std::string> N = G;
      N.push_back("-fnative-machine");
      std::optional<DriverAnswer> PA = askDriver(Cmd.CommandLine[0], G);
      std::optional<DriverAnswer> NA = askDriver(Cmd.CommandLine[0], N);
      if (!PA || !NA) {
        Errs << "the driver '" << Cmd.CommandLine[0]
             << "' rejects the target options of a compile\n";
        return false;
      }
      const std::string *PT = &PA->Triple, *NT = &NA->Triple;
      if (Asked.size() == 1 || *PT != *NT) {
        F = G;
        Cross = *PT != *NT;
        NativeTriple = llvm::Triple(*NT);
        NativeTargetArg.clear();
        forEachOption(
            G, llvm::opt::Visibility(options::ClangOption),
            [&](const llvm::opt::Arg &A, ArrayRef<std::string> W) {
              if (A.getOption().matches(options::OPT_fnative_target_EQ))
                NativeTargetArg = llvm::join(W, "");
            });
      }
      if (*PT != *NT)
        break;
    }
    bool LibCxx = llvm::is_contained(F, "-stdlib=libc++");
    std::string Lib =
        NativeTriple.isOSDarwin()
            ? "libc++.1.dylib"
            : (NativeTriple.isOSWindows() ? ""
                                          : (LibCxx ? "libc++.so.1"
                                                    : "libstdc++.so.6"));
    if (!Lib.empty()) {
      std::vector<std::string> Q = F;
      Q.push_back("-fnative-machine");
      std::optional<DriverAnswer> A =
          askDriver(Cmds.front().CommandLine[0], Q, Lib);
      const std::string *Found = A ? &A->File : nullptr;
      if (Found && llvm::sys::path::is_absolute(*Found)) {
        SmallString<256> RealDir;
        if (!llvm::sys::fs::real_path(llvm::sys::path::parent_path(*Found),
                                      RealDir) &&
            std::string(RealDir) != ownRuntimeDir(Lib))
          RuntimePath.push_back(gcpp::planFile(RealDir, "/"));
      }
    }
  }
  bool Windows = NativeTriple.isOSWindows();
  // A DLL named in native-link (a shared library's runtime location, 4.1:
  // the CMake package gives an imported target's beside its import library)
  // is not linked: its directory is where the compiler finds it
  // (-fnative-library-dir=, DllDirs).
  auto RuntimeOnly = [&](StringRef S) {
    return Windows && S.size() > 4 && S.take_back(4).equals_insensitive(".dll");
  };

  // The native-machine compiles are scanned for the native machine (4.6):
  // -fnative-machine, the native target, the target's native compile
  // options.
  auto NativeFirst = [&](size_t I) {
    std::vector<std::string> First{"-fnative-machine"};
    AddNativeTarget(First, Cmds[I]);
    return First;
  };
  std::vector<Unit> Units(Cmds.size());
  for (size_t I = 0; I != Cmds.size(); ++I)
    if (!S.scan(ForScan(Cmds[I]), Cmds[I].Directory, Units[I], NativeFirst(I),
                Targets[TargetOf[I]].NativeCompileOptions))
      return false;

  // Native copies (4.6): project targets named in native-link, and what they
  // reach through links, in a cross build; in a build for the program's
  // machine, those whose build waits for the native step: a target whose
  // compiles, or those of a target it reaches through links, load native code.
  std::vector<bool> Loads(Targets.size(), false);
  for (size_t I = 0; I != Cmds.size(); ++I) {
    llvm::opt::InputArgList Args;
    for (const DriverArg &D : driverArgs(Cmds[I].CommandLine, Args))
      if (isLoadArg(D, LoadDir, Cmds[I].Directory))
        Loads[TargetOf[I]] = true;
  }
  auto WaitsForNative = [&](size_t T) {
    std::vector<size_t> Queue{T};
    std::set<size_t> Seen{T};
    for (size_t Q = 0; Q != Queue.size(); ++Q) {
      if (Loads[Queue[Q]])
        return true;
      for (const std::string &Ln : Targets[Queue[Q]].Links)
        if (Seen.insert(TargetIndex[Ln]).second)
          Queue.push_back(TargetIndex[Ln]);
    }
    return false;
  };
  std::vector<bool> HasCopy(Targets.size(), false);
  {
    std::vector<size_t> Todo;
    for (const TargetDesc &D : Targets)
      for (const TargetDesc::Item &I : D.NativeLink) {
        if (I.Target.empty())
          continue;
        size_t R = TargetIndex[I.Target];
        // An executable cannot be linked (4.6).
        if (Targets[R].Kind == "executable") {
          Errs << "target '" << D.Name << "': native-link names '" << I.Target
               << "', an executable; a native link takes libraries\n";
          return false;
        }
        if (Cross || WaitsForNative(R))
          Todo.push_back(R);
      }
    while (!Todo.empty()) {
      size_t T = Todo.back();
      Todo.pop_back();
      if (HasCopy[T] || Targets[T].Kind == "interface")
        continue;
      HasCopy[T] = true;
      for (const std::string &L : Targets[T].Links)
        Todo.push_back(TargetIndex[L]);
    }
  }

  // Which compiles are needed: every first compile; from the roots (the
  // second compile of every unit with a native version, the third compiles
  // of the native copies), what each needed native-machine compile imports.
  // An import gives the target version (4.5); a name no unit provides is an
  // imported module of the unit's target, or an error.
  llvm::StringMap<std::vector<size_t>> ByModule;
  for (size_t I = 0; I != Units.size(); ++I)
    if (Units[I].K == Unit::Interface || Units[I].K == Unit::Partition)
      ByModule[Units[I].Base].push_back(I);
  auto VariantOf = [](bool NV, bool NM) -> size_t {
    for (size_t V = 0; V != 3; ++V)
      if (Variants[V].NV == NV && Variants[V].NM == NM)
        return V;
    return 0;
  };
  std::vector<std::array<bool, 3>> Needed(Units.size(), {true, false, false});
  std::vector<std::pair<size_t, size_t>> Todo;
  for (size_t I = 0; I != Units.size(); ++I) {
    // The standard library's modules are compiled by the build system's own
    // mechanism (CMake's import std), for the program; the native machine's
    // are compiled from the library's sources as imported modules.
    if (gcpp::isStdModule(Units[I].Base))
      continue;
    if (Units[I].has(NativeVersion))
      Todo.push_back({I, 1});
    if (HasCopy[TargetOf[I]])
      Todo.push_back({I, 2});
  }
  // Imported modules for the native machine: name -> index, in the order of
  // first requirement.
  std::vector<PlannedImport> Imports;
  llvm::StringMap<size_t> ImportIndex;
  std::vector<std::pair<size_t, size_t>> ImportFrom; // requiring unit, variant
  bool OK = true;
  // The command an imported module's compile starts with: that of the
  // native-machine compiles of unit \p U.
  auto BaseOf = [&](size_t U) {
    size_t T = TargetOf[U];
    std::string Object;
    std::vector<std::string> B{Cmds[U].CommandLine.front(), "-fnative-machine"};
    AddNativeTarget(B, Cmds[U]);
    for (std::string &A : keptArgs(Cmds[U], LoadDir, true, Object))
      B.push_back(std::move(A));
    for (const std::string &A : Targets[T].NativeCompileOptions)
      B.push_back(A);
    return B;
  };
  // Resolves a required name of a native-machine compile of unit \p U, or of
  // an imported module that compile requires, in target \p T.
  std::function<void(StringRef, size_t, size_t, size_t)> Require =
      [&](StringRef Name, size_t U, size_t V, size_t T) {
        StringRef Base = Name.split(':').first;
        bool Partition = Name.contains(':');
        if (!gcpp::isStdModule(Name)) {
          auto It = ByModule.find(Base);
          if (It != ByModule.end()) {
            bool IV = Partition && Units[U].Base == Base && Variants[V].NV;
            for (size_t W : It->second)
              if (Units[W].has(IV ? NativeVersion : TargetVersion))
                Todo.push_back({W, VariantOf(IV, true)});
            // Implementation units go with their module's version.
            for (size_t W = 0; W != Units.size(); ++W)
              if (Units[W].K == Unit::Implementation && Units[W].Base == Base &&
                  Units[W].has(IV ? NativeVersion : TargetVersion))
                Todo.push_back({W, VariantOf(IV, true)});
            return;
          }
        }
        // An imported module, by the name native-machine compiles require.
        std::string Key = requiredName(Name, "", false, true);
        if (ImportIndex.count(Key))
          return;
        for (const auto &[IName, Source] : Targets[T].Imported)
          if (IName == Name) {
            ImportIndex[Key] = Imports.size();
            PlannedImport P;
            P.Name = Key;
            P.Source = Source;
            P.Output = In("imported/" + Name.str() + "@for-native.pcm");
            Imports.push_back(std::move(P));
            ImportFrom.push_back({U, V});
            return;
          }
        // The standard library's own modules, from its sources.
        std::string Why;
        if (gcpp::isStdModule(Name)) {
          std::vector<std::string> B = BaseOf(U);
          std::vector<std::string> Flags;
          std::string Source = stdModuleSource(
              B.front(), std::vector<std::string>(B.begin() + 1, B.end()),
              Name, Why, Flags);
          if (!Source.empty()) {
            ImportIndex[Key] = Imports.size();
            PlannedImport P;
            P.Name = Key;
            P.Source = Source;
            P.Flags = std::move(Flags);
            P.Output = In("imported/" + Name.str() + "@for-native.pcm");
            Imports.push_back(std::move(P));
            ImportFrom.push_back({U, V});
            return;
          }
        }
        Errs << "'" << Name << "', required by the "
             << (V == 1 ? "native-version" : "native-machine")
             << " compile of " << Units[U].Source
             << ", is provided by no unit and is not an imported module of "
                "target '"
             << Targets[T].Name << "'";
        if (!Why.empty())
          Errs << " (" << Why << ")";
        Errs << "\n";
        OK = false;
      };
  // The scan of compile V of unit U; the third compile's when first asked.
  auto ScanOf = [&](size_t U, size_t V) -> const VersionScan * {
    Unit &Un = Units[U];
    if (Variants[V].NV || !Variants[V].NM)
      return &Un.V[Variants[V].NV ? NativeVersion : TargetVersion];
    if (!Un.TargetForNative &&
        !S.scanTargetForNative(ForScan(Cmds[U]), Cmds[U].Directory, Un,
                               NativeFirst(U),
                               Targets[TargetOf[U]].NativeCompileOptions))
      return nullptr;
    return &*Un.TargetForNative;
  };
  auto Drain = [&] {
    while (!Todo.empty()) {
      auto [U, V] = Todo.back();
      Todo.pop_back();
      if (Needed[U][V])
        continue;
      Needed[U][V] = true;
      const VersionScan *Scan = ScanOf(U, V);
      if (!Scan) {
        OK = false;
        continue;
      }
      for (const Import &Imp : Scan->Imports)
        Require(Imp.Name, U, V, TargetOf[U]);
    }
  };
  Drain();
  if (!OK)
    return false;
  // The imported modules' scans: their own requires are followed the same
  // way (and may need more compiles).
  std::vector<std::vector<std::string>> ImportBase;
  for (size_t K = 0; K != Imports.size(); ++K) {
    size_t U = ImportFrom[K].first;
    ImportBase.push_back(BaseOf(U));
    CompileCommand SC;
    SC.Directory = Cmds[U].Directory;
    SC.Filename = Imports[K].Source;
    SC.CommandLine = ImportBase.back();
    llvm::append_range(SC.CommandLine, Imports[K].Flags);
    // A module interface, whatever its extension (libstdc++'s std.cc).
    SC.CommandLine.push_back("-x");
    SC.CommandLine.push_back("c++-module");
    SC.CommandLine.push_back("-c");
    SC.CommandLine.push_back(Imports[K].Source);
    SC.CommandLine.push_back("-o");
    SC.CommandLine.push_back(Imports[K].Output + ".o");
    Unit IU;
    if (!S.scan(ForScan(SC), SC.Directory, IU))
      return false;
    llvm::StringSet<> Seen;
    for (const Import &Imp : IU.V[TargetVersion].Imports) {
      std::string N = requiredName(Imp.Name, IU.Module, false, true);
      if (Seen.insert(N).second)
        Imports[K].Requires.push_back(N);
      Require(Imp.Name, U, 2, TargetOf[U]);
    }
    Drain();
    if (!OK)
      return false;
  }

  S.prune();

  // Module outputs of the needed compiles; the commands need them all.
  std::vector<PlannedCompile> Plan;
  llvm::StringMap<std::string> ModuleFileOf;
  for (size_t I = 0; I != Cmds.size(); ++I) {
    const Unit &Un = Units[I];
    bool Interface = Un.K == Unit::Interface || Un.K == Unit::Partition;
    for (size_t V = 0; V != 3; ++V) {
      PlannedCompile P;
      P.File = gcpp::planFile(Cmds[I].Filename, Cmds[I].Directory);
      P.V = &Variants[V];
      P.Needed = Needed[I][V];
      if (P.Needed && Interface)
        P.Provides = Un.Module + gcpp::nameSuffix(P.V->NV, P.V->NM).str();
      std::string Object;
      keptArgs(Cmds[I], LoadDir, false, Object);
      StringRef Ext = llvm::sys::path::extension(Object);
      std::string Stem = StringRef(Object).drop_back(Ext.size()).str();
      if (V != 0 && P.Needed) {
        P.A.Outputs.push_back(Stem + "." + P.V->Suffix.str() + Ext.str());
        if (Interface) {
          P.A.Outputs.push_back(Stem + "." + P.V->Suffix.str() + ".pcm");
          ModuleFileOf[*P.Provides] = P.A.Outputs.back();
        }
      }
      Plan.push_back(std::move(P));
    }
  }

  // Requires, and the imported modules' own requires (scanned like units).
  for (size_t I = 0; I != Cmds.size(); ++I)
    for (size_t V = 0; V != 3; ++V) {
      PlannedCompile &P = Plan[3 * I + V];
      if (!P.Needed)
        continue;
      const Unit &Un = Units[I];
      llvm::StringSet<> Seen;
      auto Add = [&](std::string N) {
        if (Seen.insert(N).second)
          P.Requires.push_back(std::move(N));
      };
      if (Un.K == Unit::Implementation)
        Add(Un.Base + gcpp::nameSuffix(P.V->NV, P.V->NM).str());
      for (const Import &Imp : ScanOf(I, V)->Imports)
        Add(requiredName(Imp.Name, Un.Module, P.V->NV, P.V->NM));
    }

  // The load arguments of each target, and its native library.
  std::vector<std::string> LibFile(Targets.size()), LibLinkInput(Targets.size()),
      CopyFile(Targets.size()), CopyLinkInput(Targets.size());
  std::vector<std::vector<std::string>> LibObjects(Targets.size()),
      CopyObjects(Targets.size());
  for (size_t I = 0; I != Cmds.size(); ++I) {
    size_t T = TargetOf[I];
    for (size_t V = 1; V != 3; ++V) {
      const PlannedCompile &P = Plan[3 * I + V];
      if (!P.Needed)
        continue;
      // The native library has every second and third compile (4.6); a
      // native copy has the third compiles.
      LibObjects[T].push_back(P.A.Outputs.front());
      if (V == 2 && HasCopy[T])
        CopyObjects[T].push_back(P.A.Outputs.front());
    }
  }
  for (size_t T = 0; T != Targets.size(); ++T) {
    const std::string &N = Targets[T].Name;
    if (!LibObjects[T].empty()) {
      LibFile[T] = Windows ? In("native/" + N + ".native.dll")
                           : In("native/lib" + N + ".native" +
                                (NativeTriple.isOSDarwin() ? ".dylib" : ".so"));
      LibLinkInput[T] = Windows ? In("native/" + N + ".native.lib") : LibFile[T];
    }
    if (HasCopy[T]) {
      bool Static = Targets[T].Kind != "shared";
      bool MSVC = NativeTriple.isWindowsMSVCEnvironment();
      CopyFile[T] =
          Static ? (MSVC ? In("native/" + N + ".native-copy.lib")
                         : In("native/lib" + N + ".native-copy.a"))
                 : (Windows ? In("native/" + N + ".native-copy.dll")
                            : In("native/lib" + N + ".native-copy" +
                                 (NativeTriple.isOSDarwin() ? ".dylib" : ".so")));
      // What links it: on Windows a DLL's import library.
      CopyLinkInput[T] = (!Static && Windows)
                             ? In("native/" + N + ".native-copy.lib")
                             : CopyFile[T];
    }
  }
  // Windows has no run paths: the compiler is told where the DLLs a native
  // library needs are (4.4, -fnative-library-dir=): <dir>/native, and the
  // directories of the other libraries its native link names (a DLL is
  // looked for next to its import library).
  auto DllDirs = [&](size_t X, std::vector<std::string> &Dirs) {
    if (!Windows)
      return;
    appendUnique(Dirs, In("native"));
    // The strings of native-link as the driver reads them: the directory of
    // each file, and each -L directory (a library whose DLL is not next to
    // its import library gives that directory in native-link itself).
    std::vector<std::string> Strs;
    for (const TargetDesc::Item &I : Targets[X].NativeLink)
      if (I.Target.empty())
        Strs.push_back(I.Str);
    std::vector<std::string> DirOf(Strs.size());
    forEachOption(Strs, llvm::opt::Visibility(options::ClangOption),
                  [&](const llvm::opt::Arg &A, ArrayRef<std::string>) {
                    if (A.getOption().matches(options::OPT_L))
                      DirOf[A.getIndex()] = A.getValue();
                    else if (A.getOption().getKind() ==
                             llvm::opt::Option::InputClass)
                      DirOf[A.getIndex()] =
                          llvm::sys::path::parent_path(A.getValue()).str();
                  });
    size_t S = 0;
    for (const TargetDesc::Item &I : Targets[X].NativeLink) {
      std::string Dir;
      if (!I.Target.empty()) {
        const TargetDesc &R = Targets[TargetIndex[I.Target]];
        if (!HasCopy[TargetIndex[I.Target]] && R.File)
          Dir = llvm::sys::path::parent_path(*R.File).str();
      } else {
        Dir = DirOf[S++];
      }
      if (!Dir.empty())
        appendUnique(Dirs, Dir);
    }
  };
  auto LoadOf = [&](size_t T) {
    std::vector<std::string> L;
    std::vector<std::string> Dirs;
    std::vector<size_t> Queue{T};
    std::set<size_t> Seen{T};
    for (size_t Q = 0; Q != Queue.size(); ++Q) {
      size_t X = Queue[Q];
      if (!LibFile[X].empty()) {
        L.push_back("-fnative-macro-lib=" + LibFile[X]);
        DllDirs(X, Dirs);
      }
      for (const std::string &Ln : Targets[X].Links)
        if (Seen.insert(TargetIndex[Ln]).second)
          Queue.push_back(TargetIndex[Ln]);
    }
    if (L.empty())
      return L;
    L.push_back("-fnative-module-dir=" + In("native-modules"));
    for (const std::string &D : Dirs)
      L.push_back("-fnative-library-dir=" + D);
    return L;
  };
  // The native libraries that the native-machine compiles of target T load:
  // those of its links (Order, rule 4).
  auto NativeLoads = [&](size_t T, std::vector<std::string> &Libs,
                         std::vector<std::string> &Dirs) {
    std::vector<size_t> Queue;
    std::set<size_t> Seen{T};
    for (const std::string &Ln : Targets[T].Links)
      if (Seen.insert(TargetIndex[Ln]).second)
        Queue.push_back(TargetIndex[Ln]);
    for (size_t Q = 0; Q != Queue.size(); ++Q) {
      size_t X = Queue[Q];
      if (!LibFile[X].empty()) {
        appendUnique(Libs, LibFile[X]);
        DllDirs(X, Dirs);
      }
      for (const std::string &Ln : Targets[X].Links)
        if (Seen.insert(TargetIndex[Ln]).second)
          Queue.push_back(TargetIndex[Ln]);
    }
  };

  // Step libraries (4.6: the plan step builds native versions in import
  // order). A native-machine compile that imports a module of its own target
  // which has a native version, or imports one that has, loads that module's
  // step library: the module's native-machine objects, linked before the
  // compile with the step libraries of the modules of the target it imports.
  // So a call of a native_eval function of the same target runs while the
  // target's own native library is not linked yet. A module's own units (its
  // implementation units and partitions) need none of it: they see its
  // native version directly.
  llvm::StringMap<size_t> ProvidedBy;
  for (size_t I = 0; I != Cmds.size(); ++I)
    for (size_t V = 1; V != 3; ++V)
      if (const PlannedCompile &P = Plan[3 * I + V]; P.Needed && P.Provides)
        ProvidedBy[*P.Provides] = I;
  auto PrimaryOf = [&](size_t I) {
    return StringRef(Units[I].K == Unit::Implementation ? Units[I].Base
                                                        : Units[I].Module)
        .split(':')
        .first;
  };
  auto SameTargetImports = [&](size_t I, size_t V) {
    std::vector<size_t> Out;
    for (const std::string &R : Plan[3 * I + V].Requires)
      if (auto It = ProvidedBy.find(R);
          It != ProvidedBy.end() && It->second != I &&
          TargetOf[It->second] == TargetOf[I] &&
          PrimaryOf(It->second) != PrimaryOf(I) &&
          llvm::find(Out, It->second) == Out.end())
        Out.push_back(It->second);
    return Out;
  };
  auto StepImports = [&](size_t I) {
    std::vector<size_t> Out;
    for (size_t V = 1; V != 3; ++V)
      if (Plan[3 * I + V].Needed)
        for (size_t J : SameTargetImports(I, V))
          if (llvm::find(Out, J) == Out.end())
            Out.push_back(J);
    return Out;
  };
  std::vector<signed char> HasNativeMemo(Cmds.size(), -1);
  std::function<bool(size_t)> HasNative = [&](size_t J) -> bool {
    if (HasNativeMemo[J] >= 0)
      return HasNativeMemo[J];
    HasNativeMemo[J] = 0;
    bool R = Plan[3 * J + 1].Needed;
    for (size_t K : StepImports(J))
      R |= HasNative(K);
    HasNativeMemo[J] = R;
    return R;
  };
  std::vector<char> HasStep(Cmds.size(), 0);
  std::function<void(size_t)> MarkStep = [&](size_t J) {
    if (HasStep[J])
      return;
    HasStep[J] = 1;
    for (size_t K : StepImports(J))
      MarkStep(K);
  };
  for (size_t I = 0; I != Cmds.size(); ++I)
    for (size_t V = 1; V != 3; ++V)
      if (Plan[3 * I + V].Needed)
        for (size_t J : SameTargetImports(I, V))
          if (HasNative(J))
            MarkStep(J);
  std::vector<std::string> StepFile(Cmds.size()), StepLinkInput(Cmds.size());
  for (size_t J = 0; J != Cmds.size(); ++J) {
    if (!HasStep[J])
      continue;
    std::string N = Targets[TargetOf[J]].Name + "." + Units[J].Module + ".step";
    std::replace(N.begin(), N.end(), ':', '-');
    StepFile[J] = Windows ? In("native/" + N + ".dll")
                          : In("native/lib" + N +
                               (NativeTriple.isOSDarwin() ? ".dylib" : ".so"));
    StepLinkInput[J] = Windows ? In("native/" + N + ".lib") : StepFile[J];
  }

  // The commands of the needed native-machine compiles.
  for (size_t I = 0; I != Cmds.size(); ++I) {
    size_t T = TargetOf[I];
    std::vector<std::string> TargetLibs, TargetDirs;
    NativeLoads(T, TargetLibs, TargetDirs);
    for (size_t V = 0; V != 3; ++V) {
      PlannedCompile &P = Plan[3 * I + V];
      if (V == 0) {
        P.Command = Cmds[I].CommandLine;
        continue;
      }
      if (!P.Needed)
        continue;
      std::vector<std::string> Libs = TargetLibs, Dirs = TargetDirs;
      for (size_t J : SameTargetImports(I, V))
        if (HasStep[J] && HasNative(J)) {
          appendUnique(Libs, StepFile[J]);
          if (Windows)
            appendUnique(Dirs, In("native"));
        }
      std::string Object;
      std::vector<std::string> C{Cmds[I].CommandLine.front()};
      if (P.V->NV)
        C.push_back("-fmodule-version=native");
      C.push_back("-fnative-machine");
      AddNativeTarget(C, Cmds[I]);
      if (P.A.Outputs.size() > 1 &&
          driver::types::lookupTypeForExtension(
              llvm::sys::path::extension(P.File).drop_front()) !=
              driver::types::TY_CXXModule) {
        // An interface the driver does not know by its extension (.ixx,
        // .mpp): CMake says this in the module map, which the plan drops.
        C.push_back("-x");
        C.push_back("c++-module");
      }
      for (std::string &A : keptArgs(Cmds[I], LoadDir, false, Object))
        C.push_back(std::move(A));
      for (const std::string &A : Targets[T].NativeCompileOptions)
        C.push_back(A);
      C.push_back("-o");
      C.push_back(P.A.Outputs[0]);
      if (P.A.Outputs.size() > 1) {
        C.push_back("-fmodule-output=" + P.A.Outputs[1]);
        // A native interface compile copies its module file there.
        if (P.V->NV)
          C.push_back("-fnative-module-dir=" + In("native-modules"));
      }
      P.A.Inputs.push_back(P.File);
      for (const std::string &R : P.Requires) {
        std::string MF = ModuleFileOf.lookup(R);
        if (MF.empty())
          if (auto It = ImportIndex.find(R); It != ImportIndex.end())
            MF = Imports[It->second].Output;
        if (MF.empty())
          continue;
        C.push_back("-fmodule-file=" + R + "=" + MF);
        P.A.Inputs.push_back(MF);
      }
      P.A.Order.emplace();
      // The load arguments of the links (4.6, in their order).
      for (const std::string &L : Libs) {
        C.push_back("-fnative-macro-lib=" + L);
        P.A.Order->push_back(L);
      }
      if (!Libs.empty())
        C.push_back("-fnative-module-dir=" + In("native-modules"));
      for (const std::string &D : Dirs)
        C.push_back("-fnative-library-dir=" + D);
      P.A.Depfile = P.A.Outputs[0] + ".d";
      C.push_back("-MD");
      C.push_back("-MF");
      C.push_back(P.A.Depfile);
      P.A.Command = std::move(C);
    }
  }

  // The imported modules' compiles: the command of the first compile that
  // requires each, for its source.
  for (size_t K = 0; K != Imports.size(); ++K) {
    PlannedImport &M = Imports[K];
    std::vector<std::string> C = ImportBase[K];
    llvm::append_range(C, M.Flags);
    C.push_back("--precompile");
    C.push_back("-x");
    C.push_back("c++-module");
    C.push_back(M.Source);
    C.push_back("-o");
    C.push_back(M.Output);
    M.A.Inputs.push_back(M.Source);
    for (const std::string &R : M.Requires) {
      std::string MF = ModuleFileOf.lookup(R);
      if (MF.empty())
        if (auto It = ImportIndex.find(R); It != ImportIndex.end())
          MF = Imports[It->second].Output;
      if (MF.empty())
        continue;
      C.push_back("-fmodule-file=" + R + "=" + MF);
      M.A.Inputs.push_back(MF);
    }
    M.A.Depfile = M.Output + ".d";
    C.push_back("-MD");
    C.push_back("-MF");
    C.push_back(M.A.Depfile);
    M.A.Command = std::move(C);
    M.A.Outputs.push_back(M.Output);
  }

  // The links: per target, its native copy, then its native library.
  std::vector<PlannedLink> Links;
  // A DLL exports only what it declares: native libraries and copies export
  // every definition, so the compiler's generated entries (and what links a
  // copy) reach their functions (4.4). The MSVC link writes the import
  // library next to the DLL (<name>.native.lib); the mingw one is asked to.
  auto WindowsDll = [&](std::vector<std::string> &C, const std::string &Imp) {
    if (!Windows)
      return;
    C.push_back("-Wl,-export-all-symbols");
    if (!NativeTriple.isWindowsMSVCEnvironment())
      C.push_back("-Wl,--out-implib," + Imp);
  };
  // Run paths: <dir>/native, and the directories of the other shared
  // libraries linked, so the loader finds them when the compiler loads the
  // library (4.4: the build system passes their locations).
  auto Rpath = [&](std::vector<std::string> &C,
                   const std::vector<std::string> &Items) {
    if (Windows)
      return;
    std::vector<std::string> Dirs{In("native")};
    for (const std::string &I : Items) {
      StringRef F(I);
      if (F.starts_with("-") ||
          !(F.ends_with(".so") || F.contains(".so.") || F.ends_with(".dylib")))
        continue;
      StringRef Dir = llvm::sys::path::parent_path(F);
      if (!Dir.empty())
        appendUnique(Dirs, Dir.str());
    }
    for (const std::string &Dir : Dirs)
      C.push_back("-Wl,-rpath," + Dir);
  };
  std::function<void(size_t, std::vector<std::string> &, std::set<size_t> &)>
      CopyItems = [&](size_t T, std::vector<std::string> &Out,
                      std::set<size_t> &Seen) {
        if (!Seen.insert(T).second)
          return;
        if (!CopyLinkInput[T].empty())
          Out.push_back(CopyLinkInput[T]);
        if (Targets[T].Kind == "shared")
          return;
        for (const std::string &Ln : Targets[T].Links)
          CopyItems(TargetIndex[Ln], Out, Seen);
        for (const std::string &L : Targets[T].Link)
          Out.push_back(L);
      };
  std::function<void(size_t, std::vector<std::string> &, std::set<size_t> &)>
      LibsOfLinks = [&](size_t T, std::vector<std::string> &Out,
                        std::set<size_t> &Seen) {
        for (const std::string &Ln : Targets[T].Links) {
          size_t X = TargetIndex[Ln];
          if (!Seen.insert(X).second)
            continue;
          if (!LibLinkInput[X].empty())
            appendUnique(Out, LibLinkInput[X]);
          else
            LibsOfLinks(X, Out, Seen);
        }
      };
  auto FilesOf = [](const std::vector<std::string> &Items,
                    std::vector<std::string> &Inputs) {
    for (const std::string &I : Items)
      if (!StringRef(I).starts_with("-"))
        appendUnique(Inputs, I);
  };
  for (size_t T = 0; T != Targets.size(); ++T) {
    const TargetDesc &D = Targets[T];
    const CompileCommand *First = nullptr;
    for (size_t I = 0; I != Cmds.size() && !First; ++I)
      if (TargetOf[I] == T)
        First = &Cmds[I];
    if (!First)
      continue;
    std::vector<std::string> Head{First->CommandLine.front()};
    for (std::string &A : targetFlags(*First))
      Head.push_back(std::move(A));
    Head.push_back("-fnative-machine");
    AddNativeTarget(Head, *First);
    if (HasCopy[T]) {
      PlannedLink L;
      L.Target = D.Name;
      bool Static = D.Kind != "shared";
      L.Kind = Static ? "copy-static" : "copy-shared";
      std::vector<std::string> C = Head;
      C.push_back(Static ? "--emit-static-lib" : "-shared");
      for (const std::string &O : CopyObjects[T]) {
        C.push_back(O);
        L.A.Inputs.push_back(O);
      }
      if (!Static) {
        std::vector<std::string> Items;
        std::set<size_t> Seen{T};
        for (const std::string &Ln : D.Links)
          CopyItems(TargetIndex[Ln], Items, Seen);
        for (const std::string &I : D.Link)
          Items.push_back(I);
        FilesOf(Items, L.A.Inputs);
        C.insert(C.end(), Items.begin(), Items.end());
        Rpath(C, Items);
        WindowsDll(C, CopyLinkInput[T]);
      }
      C.push_back("-o");
      C.push_back(CopyFile[T]);
      L.A.Outputs.push_back(CopyFile[T]);
      if (CopyLinkInput[T] != CopyFile[T])
        L.A.Outputs.push_back(CopyLinkInput[T]);
      L.A.Command = std::move(C);
      Links.push_back(std::move(L));
    }
    if (!LibFile[T].empty()) {
      PlannedLink L;
      L.Target = D.Name;
      L.Kind = "native";
      std::vector<std::string> C = Head;
      C.push_back("-shared");
      for (const std::string &O : LibObjects[T]) {
        C.push_back(O);
        L.A.Inputs.push_back(O);
      }
      std::vector<std::string> Items;
      // Its third compiles need what the target's copy links: the copies of
      // its links and its link items.
      if (HasCopy[T]) {
        std::set<size_t> Seen{T};
        for (const std::string &Ln : D.Links)
          CopyItems(TargetIndex[Ln], Items, Seen);
        for (const std::string &Ln : D.Link)
          Items.push_back(Ln);
      }
      for (const TargetDesc::Item &I : D.NativeLink) {
        if (I.Target.empty()) {
          if (!RuntimeOnly(I.Str))
            Items.push_back(I.Str);
          continue;
        }
        size_t R = TargetIndex[I.Target];
        if (HasCopy[R]) {
          std::set<size_t> Seen;
          CopyItems(R, Items, Seen);
        } else if (Targets[R].File) {
          Items.push_back(*Targets[R].File);
        } else {
          Errs << "target '" << D.Name << "': native-link target '" << I.Target
               << "' has no file to link\n";
          return false;
        }
      }
      std::set<size_t> Seen{T};
      LibsOfLinks(T, Items, Seen);
      for (size_t J = 0; J != Cmds.size(); ++J) {
        if (!HasStep[J] || TargetOf[J] != T)
          continue;
        PlannedLink SL;
        SL.Target = D.Name;
        SL.Kind = "step";
        std::vector<std::string> SC = Head;
        SC.push_back("-shared");
        for (size_t V = 1; V != 3; ++V)
          if (const PlannedCompile &P = Plan[3 * J + V]; P.Needed) {
            SC.push_back(P.A.Outputs.front());
            SL.A.Inputs.push_back(P.A.Outputs.front());
          }
        std::vector<std::string> SItems;
        for (size_t K : StepImports(J))
          SItems.push_back(StepLinkInput[K]);
        SItems.insert(SItems.end(), Items.begin(), Items.end());
        FilesOf(SItems, SL.A.Inputs);
        SC.insert(SC.end(), SItems.begin(), SItems.end());
        for (const std::string &O : D.NativeLinkOptions)
          SC.push_back(O);
        Rpath(SC, SItems);
        WindowsDll(SC, StepLinkInput[J]);
        SC.push_back("-o");
        SC.push_back(StepFile[J]);
        SL.A.Outputs.push_back(StepFile[J]);
        if (StepLinkInput[J] != StepFile[J])
          SL.A.Outputs.push_back(StepLinkInput[J]);
        SL.A.Command = std::move(SC);
        Links.push_back(std::move(SL));
      }
      FilesOf(Items, L.A.Inputs);
      C.insert(C.end(), Items.begin(), Items.end());
      for (const std::string &O : D.NativeLinkOptions)
        C.push_back(O);
      Rpath(C, Items);
      WindowsDll(C, LibLinkInput[T]);
      C.push_back("-o");
      C.push_back(LibFile[T]);
      L.A.Outputs.push_back(LibFile[T]);
      if (LibLinkInput[T] != LibFile[T])
        L.A.Outputs.push_back(LibLinkInput[T]);
      L.A.Command = std::move(C);
      Links.push_back(std::move(L));
    }
  }

  // A cycle among the native step's actions (4.6): a native library whose
  // link reaches a native copy whose compiles load that library.
  {
    struct Node {
      const Action *A;
      std::string What;
    };
    std::vector<Node> Nodes;
    for (const PlannedCompile &P : Plan)
      if (P.Needed && P.V->NM)
        Nodes.push_back(
            {&P.A, "the compile of " + P.File +
                       " for the native "
                       "machine (target '" +
                       Targets[TargetOf[(&P - Plan.data()) / 3]].Name + "')"});
    for (const PlannedImport &M : Imports)
      Nodes.push_back({&M.A, "the compile of imported module " + M.Name});
    for (const PlannedLink &L : Links)
      Nodes.push_back({&L.A, (L.Kind == "native" ? "the native library of '"
                              : L.Kind == "step"
                                  ? "a step library of '"
                                  : "the native copy of '") +
                                 L.Target + "'"});
    llvm::StringMap<size_t> Producer;
    for (size_t N = 0; N != Nodes.size(); ++N)
      for (const std::string &O : Nodes[N].A->Outputs)
        Producer[O] = N;
    auto Deps = [&](size_t N) {
      std::vector<size_t> Out;
      auto Add = [&](const std::string &F) {
        if (auto It = Producer.find(F); It != Producer.end())
          Out.push_back(It->second);
      };
      for (const std::string &F : Nodes[N].A->Inputs)
        Add(F);
      if (Nodes[N].A->Order)
        for (const std::string &F : *Nodes[N].A->Order)
          Add(F);
      return Out;
    };
    // 0: not visited, 1: on the path, 2: done.
    std::vector<char> State(Nodes.size(), 0);
    std::vector<size_t> Path;
    std::function<bool(size_t)> Visit = [&](size_t N) {
      State[N] = 1;
      Path.push_back(N);
      for (size_t M : Deps(N)) {
        if (State[M] == 1) {
          Errs << "the native step has a cycle:";
          auto It = llvm::find(Path, M);
          for (; It != Path.end(); ++It)
            Errs << "\n  " << Nodes[*It].What << " needs";
          Errs << "\n  " << Nodes[M].What << "\n";
          return false;
        }
        if (State[M] == 0 && !Visit(M))
          return false;
      }
      Path.pop_back();
      State[N] = 2;
      return true;
    };
    for (size_t N = 0; N != Nodes.size(); ++N)
      if (State[N] == 0 && !Visit(N))
        return false;
  }

  // plan.json.
  PlanWriter W;
  W.open('{');
  W.key("version");
  W.raw("1");
  W.field("dir", Dir);
  W.key("cross");
  W.raw(Cross ? "true" : "false");
  W.key("compiles");
  W.open('[');
  for (const PlannedCompile &P : Plan) {
    W.item();
    W.open('{');
    W.field("file", P.File);
    W.field("module-version", P.V->NV ? "native" : "target");
    W.field("machine", P.V->NM ? "native" : "program");
    W.key("needed");
    W.raw(P.Needed ? "true" : "false");
    if (P.Needed) {
      if (P.Provides)
        W.field("provides", *P.Provides);
      W.field("requires", P.Requires);
      if (P.V->NM)
        W.action(P.A);
      else
        W.field("command", P.Command);
    }
    W.close('}');
  }
  W.close(']');
  W.key("imported");
  W.open('[');
  for (const PlannedImport &M : Imports) {
    W.item();
    W.open('{');
    W.field("name", M.Name);
    W.field("source", M.Source);
    W.field("requires", M.Requires);
    W.action(M.A);
    W.close('}');
  }
  W.close(']');
  W.key("links");
  W.open('[');
  for (const PlannedLink &L : Links) {
    W.item();
    W.open('{');
    W.field("target", L.Target);
    W.field("kind", L.Kind);
    W.field("inputs", L.A.Inputs);
    W.field("outputs", L.A.Outputs);
    W.field("command", L.A.Command);
    W.close('}');
  }
  W.close(']');
  W.key("targets");
  W.open('[');
  for (size_t T = 0; T != Targets.size(); ++T) {
    W.item();
    W.open('{');
    W.field("name", Targets[T].Name);
    W.field("load", LoadOf(T));
    W.close('}');
  }
  W.close(']');
  W.field("runtime-path", RuntimePath);
  W.close('}');
  W.Text += "\n";
  OK &= writeIfChanged(In("plan.json"), W.Text, Errs);

  // plan.d.
  std::set<std::string> Deps = S.deps();
  Deps.insert(gcpp::planFile(DatabasePath, CWD));
  Deps.insert(gcpp::planFile(TargetsPath, CWD));
  std::string D = makeEscape(In("plan.json")) + ":";
  // Not what the plan step writes itself (the load files): a dependency on
  // its own output is a cycle.
  for (const std::string &F : Deps)
    if (!StringRef(F).starts_with(LoadDir))
      D += " \\\n  " + makeEscape(F);
  OK &= writeIfChanged(In("plan.d"), D + "\n", Errs);

  // No stale native module files: only those of needed compiles stay.
  llvm::StringSet<> Keep;
  for (const PlannedCompile &P : Plan)
    if (P.Needed && P.V->NV && P.V->NM && P.Provides)
      Keep.insert(gcpp::nativeModuleFileName(*P.Provides));
  std::error_code EC;
  for (llvm::sys::fs::directory_iterator It(In("native-modules"), EC), End;
       !EC && It != End; It.increment(EC)) {
    StringRef Name = llvm::sys::path::filename(It->path());
    if (Name.ends_with(".pcm") && !Keep.contains(Name))
      llvm::sys::fs::remove(It->path());
  }
  return OK;
}
