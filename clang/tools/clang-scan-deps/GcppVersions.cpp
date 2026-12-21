//===- GcppVersions.cpp - The versions of gcpp modules in P1689 -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Every compile is one version of one unit for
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
  return std::to_string(S.getLastModificationTime().time_since_epoch().count());
}

class Scanner {
public:
  Scanner(DependencyScanningTool &Tool, StringRef CacheDir,
          llvm::raw_ostream &Errs)
      : Tool(Tool), CacheDir(CacheDir), Errs(Errs) {}

  /// Scans the target version of the unit of \p Cmd for the native machine
  /// (the third compile) into U.TargetForNative.
  bool scanTargetForNative(const CompileCommand &Cmd, StringRef CWD, Unit &U,
                           ArrayRef<std::string> NativeFirst,
                           ArrayRef<std::string> NativeLast) {
    Unit T;
    if (!scanVersion(forNative(Cmd, NativeFirst, NativeLast), CWD,
                     TargetVersion, T))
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
  /// compiled for the native machine: its scan has \p NativeFirst
  /// after the compiler and \p NativeLast at the end (-fnative-machine, the
  /// native target, the target's native compile options).
  bool scan(const CompileCommand &Cmd, StringRef CWD, Unit &U,
            ArrayRef<std::string> NativeFirst = {},
            ArrayRef<std::string> NativeLast = {}) {
    U.Source = Cmd.Filename;
    if (!scanVersion(Cmd, CWD, TargetVersion, U) ||
        !scanVersion(forNative(Cmd, NativeFirst, NativeLast), CWD,
                     NativeVersion, U))
      return false;
    // Only units with a module declaration are in a version.
    if (U.K == Unit::None)
      for (VersionScan &V : U.V)
        V.InBuild = false;
    return true;
  }

private:
  /// \p Cmd for the native machine: \p First after the compiler, \p Last at
  /// the end.
  static CompileCommand forNative(CompileCommand Cmd,
                                  ArrayRef<std::string> First,
                                  ArrayRef<std::string> Last) {
    Cmd.CommandLine.insert(Cmd.CommandLine.begin() + 1, First.begin(),
                           First.end());
    llvm::append_range(Cmd.CommandLine, Last);
    return Cmd;
  }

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
    llvm::Expected<llvm::json::Value> V =
        llvm::json::parse((*Buf)->getBuffer());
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

/// The version and machine of a compile command.
void versionOf(const std::vector<std::string> &CommandLine, bool &NativeVersion,
               bool &NativeMachine) {
  NativeVersion =
      lastValue(CommandLine, options::OPT_fmodule_version_EQ) == "native";
  NativeMachine = hasOption(CommandLine, options::OPT_fnative_machine);
}

/// The logical name an import of \p Name requires in a compile of version
/// \p NV for machine \p NM, from a unit of module \p Own. An import gives
/// the target version (there is no `native import`, which the compile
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
const Variant Variants[3] = {
    {false, false, ""}, {true, true, "n"}, {false, true, "fn"}};

/// Whether \p D loads native code (what a target's `load` list holds,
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
/// derived from, for the plan's links and the driver queries.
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
  /// The C++ standard library is MSVC's (an MSVC target without -stdlib=).
  bool MsvcStl = false;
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
  A.MsvcStl = TC.GetCXXStdlibName(C->getArgs()) == "msvcstl";
  A.Libcxx = !A.MsvcStl &&
             TC.GetCXXStdlibType(C->getArgs()) == driver::ToolChain::CST_Libcxx;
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
        if (auto S = SV.getAsString(); S && llvm::sys::path::stem(*S) == Name)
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
  // The MSVC STL's own manifest; a libc++ or libstdc++ one the search paths
  // find (the package's MinGW libc++) is another library's.
  if (A && A->MsvcStl) {
    std::string Source = msvcStdModuleSource(*A, Name);
    if (Source.empty()) {
      Why = "the MSVC STL has no module manifest (modules/modules.json)";
      return "";
    }
    Flags = {"-Wno-reserved-module-identifier",
             "-Wno-include-angled-in-module-purview"};
    return Source;
  }
  if (A && !A->Libcxx)
    A = askDriver(Compiler, Args, "libstdc++.modules.json");
  if (!A || !llvm::sys::path::is_absolute(A->File)) {
    Why = "the standard library has no module manifest";
    return "";
  }
  auto Buf = llvm::MemoryBuffer::getFile(A->File);
  if (!Buf) {
    Why = "cannot read '" + A->File + "'";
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
  Why = "'" + A->File + "' lists no module '" + Name.str() + "'";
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

/// Reads targets.json. Its paths are absolute.
class TargetsReader {
public:
  TargetsReader(StringRef Path, llvm::raw_ostream &Errs)
      : Path(Path), Errs(Errs) {}

  /// Reads the file into \p Targets and \p Wrap. Returns false on errors
  /// (diagnosed).
  bool read(std::vector<TargetDesc> &Targets, CompilerWrapper &Wrap) {
    auto Buf = llvm::MemoryBuffer::getFile(Path);
    if (!Buf) {
      Errs << "cannot read '" << Path << "'\n";
      return false;
    }
    llvm::Expected<llvm::json::Value> V =
        llvm::json::parse((*Buf)->getBuffer());
    if (!V) {
      Errs << "'" << Path << "': " << llvm::toString(V.takeError()) << "\n";
      return false;
    }
    const llvm::json::Object *Root = V->getAsObject();
    if (!Root || Root->getInteger("version") != 1)
      return bad("not a targets.json of version 1");
    if (const llvm::json::Object *W = Root->getObject("compiler"))
      if (!readCompiler(*W, Wrap))
        return false;
    const llvm::json::Array *Ts = Root->getArray("targets");
    if (!Ts)
      return bad("no \"targets\"");
    llvm::StringSet<> Names;
    for (const llvm::json::Value &TV : *Ts) {
      const llvm::json::Object *T = TV.getAsObject();
      if (!T)
        return bad("a target is not an object");
      TargetDesc D;
      if (!readTarget(*T, Names, D))
        return false;
      Targets.push_back(std::move(D));
    }
    return checkNames(Targets, Names);
  }

private:
  bool bad(StringRef What) {
    Errs << "'" << Path << "': " << What << "\n";
    return false;
  }
  bool badTarget(const TargetDesc &D, StringRef What) {
    return bad("target '" + D.Name + "': " + What.str());
  }
  static bool relative(StringRef P) { return !llvm::sys::path::is_absolute(P); }

  bool readCompiler(const llvm::json::Object &W, CompilerWrapper &Wrap) {
    auto Wr = W.getString("wrapper");
    auto Dr = W.getString("driver");
    if (!Wr || !Dr || relative(*Wr) || relative(*Dr) ||
        !stringList(W, "arguments", Wrap.Arguments))
      return bad("a \"compiler\" without an absolute \"wrapper\" and "
                 "\"driver\" and a list of \"arguments\"");
    Wrap.Wrapper = Wr->str();
    Wrap.Driver = Dr->str();
    return true;
  }

  bool readTarget(const llvm::json::Object &T, llvm::StringSet<> &Names,
                  TargetDesc &D) {
    D.Name = T.getString("name").value_or("").str();
    D.Kind = T.getString("kind").value_or("").str();
    if (D.Name.empty() || !Names.insert(D.Name).second)
      return bad("a target without a unique \"name\"");
    if (!llvm::is_contained(
            {"executable", "shared", "static", "object", "interface"}, D.Kind))
      return badTarget(D, "unknown \"kind\"");
    if (!readSources(T, D))
      return false;
    if (!stringList(T, "links", D.Links) || !stringList(T, "link", D.Link) ||
        !stringList(T, "native-compile-options", D.NativeCompileOptions) ||
        !stringList(T, "native-link-options", D.NativeLinkOptions))
      return badTarget(D, "a list is missing or not of strings");
    if (auto F = T.getString("file")) {
      if (relative(*F))
        return badTarget(D, "\"file\" is not absolute: '" + F->str() + "'");
      D.File = F->str();
    } else if (D.Kind == "static" || D.Kind == "shared") {
      return badTarget(D, "a " + D.Kind + " target without \"file\"");
    }
    return readNativeLink(T, D) && readImported(T, D);
  }

  bool readSources(const llvm::json::Object &T, TargetDesc &D) {
    const llvm::json::Array *Ss = T.getArray("sources");
    if (!Ss)
      return badTarget(D, "no \"sources\"");
    for (const llvm::json::Value &SV : *Ss) {
      const llvm::json::Object *S = SV.getAsObject();
      auto Ob = S ? S->getString("object") : std::nullopt;
      if (!Ob)
        return badTarget(D, "a source without \"object\"");
      auto F = S->getString("file");
      if (relative(*Ob) || (F && relative(*F)))
        return badTarget(D, "a source path is not absolute: '" +
                                (relative(*Ob) ? *Ob : *F).str() + "'");
      D.Sources.push_back(
          {F ? gcpp::planFile(*F, "/") : "", gcpp::planFile(*Ob, "/")});
    }
    return true;
  }

  bool readNativeLink(const llvm::json::Object &T, TargetDesc &D) {
    const llvm::json::Array *NL = T.getArray("native-link");
    if (!NL)
      return badTarget(D, "no \"native-link\"");
    for (const llvm::json::Value &IV : *NL) {
      if (auto S = IV.getAsString()) {
        // A generator expression of the build that gave nothing.
        if (!S->empty())
          D.NativeLink.push_back({S->str(), ""});
      } else if (auto *O = IV.getAsObject(); O && O->getString("target"))
        D.NativeLink.push_back({"", O->getString("target")->str()});
      else
        return badTarget(D, "a \"native-link\" item is neither a string nor "
                            "{\"target\": ...}");
    }
    return true;
  }

  bool readImported(const llvm::json::Object &T, TargetDesc &D) {
    const llvm::json::Array *IM = T.getArray("imported-modules");
    if (!IM)
      return badTarget(D, "no \"imported-modules\"");
    for (const llvm::json::Value &MV : *IM) {
      const llvm::json::Object *M = MV.getAsObject();
      auto N = M ? M->getString("name") : std::nullopt;
      auto S = M ? M->getString("source") : std::nullopt;
      if (!N || !S)
        return badTarget(D, "an imported module without name and source");
      if (relative(*S))
        return badTarget(D, "imported module '" + N->str() +
                                "': \"source\" is not absolute: '" + S->str() +
                                "'");
      D.Imported.push_back({N->str(), gcpp::planFile(*S, "/")});
    }
    return true;
  }

  /// Whether every target the targets link or native-link is in the file.
  bool checkNames(const std::vector<TargetDesc> &Targets,
                  const llvm::StringSet<> &Names) {
    for (const TargetDesc &D : Targets) {
      for (const std::string &L : D.Links)
        if (!Names.contains(L))
          return bad("target '" + D.Name + "' links '" + L +
                     "', which is not in the file");
      for (const TargetDesc::Item &I : D.NativeLink)
        if (!I.Target.empty() && !Names.contains(I.Target))
          return badTarget(D, "native-link target '" + I.Target +
                                  "' is not in the file");
    }
    return true;
  }

  std::string Path;
  llvm::raw_ostream &Errs;
};

/// A compile, an imported module's compile or a link of the plan.
struct Action {
  std::vector<std::string> Command, Inputs, Outputs;
  /// The native libraries a second or third compile may load (`order`):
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

/// plan.json's JSON writer: two-space indentation, one key per line,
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
  void field(StringRef K, StringRef S) {
    key(K);
    str(S);
  }
  void field(StringRef K, const std::vector<std::string> &L) {
    key(K);
    list(L);
  }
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

namespace {
/// The actions of the native step as a graph: an action needs those that
/// produce its inputs and the native libraries it loads (its order).
class ActionGraph {
public:
  void add(const Action &A, std::string What) {
    Nodes.push_back({&A, std::move(What)});
  }

  /// Whether the graph has no cycle; one is diagnosed to \p Errs.
  bool acyclic(llvm::raw_ostream &Errs) {
    for (size_t N = 0; N != Nodes.size(); ++N)
      for (const std::string &O : Nodes[N].A->Outputs)
        Producer[O] = N;
    State.assign(Nodes.size(), NotVisited);
    for (size_t N = 0; N != Nodes.size(); ++N)
      if (State[N] == NotVisited && !visit(N, Errs))
        return false;
    return true;
  }

private:
  struct Node {
    const Action *A;
    std::string What;
  };
  enum VisitState : char { NotVisited, OnPath, Done };

  std::vector<size_t> needs(size_t N) const {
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
  }

  bool visit(size_t N, llvm::raw_ostream &Errs) {
    State[N] = OnPath;
    Path.push_back(N);
    for (size_t M : needs(N)) {
      if (State[M] == OnPath) {
        Errs << "the native step has a cycle:";
        for (auto It = llvm::find(Path, M); It != Path.end(); ++It)
          Errs << "\n  " << Nodes[*It].What << " needs";
        Errs << "\n  " << Nodes[M].What << "\n";
        return false;
      }
      if (State[M] == NotVisited && !visit(M, Errs))
        return false;
    }
    Path.pop_back();
    State[N] = Done;
    return true;
  }

  std::vector<Node> Nodes;
  llvm::StringMap<size_t> Producer;
  std::vector<VisitState> State;
  std::vector<size_t> Path;
};

/// The compile commands of \p Commands, those of the compiler driver
/// \p Wrap names read as the clang's: its options are the program's, as the
/// driver passes them on.
std::vector<CompileCommand> unwrapped(ArrayRef<CompileCommand> Commands,
                                      const CompilerWrapper &Wrap) {
  std::vector<CompileCommand> Out(Commands.begin(), Commands.end());
  if (Wrap.Wrapper.empty())
    return Out;
  std::string W = gcpp::planFile(Wrap.Wrapper, "");
  for (CompileCommand &C : Out)
    if (!C.CommandLine.empty() &&
        gcpp::planFile(C.CommandLine.front(), C.Directory) == W) {
      std::vector<std::string> L{Wrap.Driver};
      llvm::append_range(L, Wrap.Arguments);
      L.insert(L.end(), C.CommandLine.begin() + 1, C.CommandLine.end());
      C.CommandLine = std::move(L);
    }
  return Out;
}

/// The object a database entry compiles to, absolute.
std::string entryObject(const CompileCommand &C) {
  if (!C.Output.empty())
    return gcpp::planFile(C.Output, C.Directory);
  std::string Object;
  keptArgs(C, "", false, Object);
  return Object;
}

/// The compile of variant \p NV, \p NM in Variants.
size_t variantOf(bool NV, bool NM) {
  for (size_t V = 0; V != 3; ++V)
    if (Variants[V].NV == NV && Variants[V].NM == NM)
      return V;
  return 0;
}

/// The files of the link items \p Items (not the flags), added once to
/// \p Inputs.
void filesOf(ArrayRef<std::string> Items, std::vector<std::string> &Inputs) {
  for (const std::string &I : Items)
    if (!StringRef(I).starts_with("-"))
      appendUnique(Inputs, I);
}

/// The plan step. From the program's compile commands and targets.json it
/// works out the compiles native code needs: of every unit with a native
/// version its second compile (native version, native machine), of the
/// targets native code links (the native copies) the third compiles (target
/// version, native machine), and what those import. It plans those compiles,
/// the compiles of the modules imported for the native machine, and the
/// links of each target's native library, native copy and step libraries,
/// and writes plan.json and plan.d.
class PlanBuilder {
public:
  PlanBuilder(DependencyScanningTool &Tool, StringRef Dir,
              llvm::raw_ostream &Errs)
      : Errs(Errs), Dir(Dir), LoadDir(in("load/")),
        S(Tool, in("scan-cache"), Errs) {}

  bool run(ArrayRef<CompileCommand> Commands, StringRef DatabasePath,
           StringRef TargetsPath, StringRef CWD) {
    CompilerWrapper Wrap;
    if (!TargetsReader(TargetsPath, Errs).read(Targets, Wrap))
      return false;
    for (size_t T = 0; T != Targets.size(); ++T)
      TargetIndex[Targets[T].Name] = T;
    if (!findEntries(unwrapped(Commands, Wrap), DatabasePath))
      return false;
    for (StringRef Sub : {"native", "native-modules", "imported"})
      llvm::sys::fs::create_directories(in(Sub));
    if (!findMachines() || !scanUnits() || !findNativeCopies() ||
        !findNeededCompiles())
      return false;
    S.prune();
    planCompiles();
    planLibraries();
    planStepLibraries();
    planNativeCompileCommands();
    planImportCompiles();
    if (!planLinks() || !checkCycles())
      return false;
    bool Written = writeIfChanged(in("plan.json"), planJson(), Errs);
    Written &= writeIfChanged(in("plan.d"),
                              planDeps(DatabasePath, TargetsPath, CWD), Errs);
    pruneNativeModules();
    return Written;
  }

private:
  /// \p Sub of the plan's directory.
  std::string in(StringRef Sub) const { return Dir + "/" + Sub.str(); }

  // The units.

  /// The database entry of each unit of the targets: the one with its
  /// object, and its file when targets.json gives one.
  bool findEntries(const std::vector<CompileCommand> &Commands,
                   StringRef DatabasePath) {
    std::vector<const CompileCommand *> All;
    for (const CompileCommand &C : Commands)
      if (!hasOption(C.CommandLine, options::OPT_fmodule_version_EQ) &&
          !hasOption(C.CommandLine, options::OPT_fnative_machine))
        All.push_back(&C);
    llvm::StringMap<std::vector<const CompileCommand *>> ByObject;
    for (const CompileCommand *C : All)
      ByObject[entryObject(*C)].push_back(C);
    for (size_t T = 0; T != Targets.size(); ++T)
      for (const auto &[File, Object] : Targets[T].Sources) {
        const CompileCommand *Found = nullptr;
        if (auto It = ByObject.find(Object); It != ByObject.end())
          for (const CompileCommand *C : It->second)
            if (File.empty() ||
                gcpp::planFile(C->Filename, C->Directory) == File) {
              Found = C;
              break;
            }
        if (!Found) {
          Errs << "compilation database '" << DatabasePath
               << "' has no entry for object '" << Object << "'";
          if (!File.empty())
            Errs << " (source '" << File << "')";
          Errs << " of target '" << Targets[T].Name << "'\n";
          return false;
        }
        Cmds.push_back(*Found);
        TargetOf.push_back(T);
      }
    return true;
  }

  /// \p C without its load arguments, for a scan: the native libraries may
  /// not exist yet.
  CompileCommand forScan(CompileCommand C) const {
    std::vector<std::string> Words{C.CommandLine.front()};
    llvm::opt::InputArgList Args;
    for (const DriverArg &D : driverArgs(C.CommandLine, Args))
      if (!isLoadArg(D, LoadDir, C.Directory))
        llvm::append_range(Words, D.Words);
    C.CommandLine = std::move(Words);
    return C;
  }

  /// The native target of the build, given with -fnative-target= on the
  /// compiles of the targets that use gcpp, added to the native-machine
  /// command \p V of \p Cmd: a target that does not use gcpp (a native copy)
  /// has none of its own.
  void addNativeTarget(std::vector<std::string> &V,
                       const CompileCommand &Cmd) const {
    if (NativeTargetArg.empty() ||
        hasOption(Cmd.CommandLine, options::OPT_fnative_target_EQ))
      return;
    V.push_back(NativeTargetArg);
  }

  /// What a scan of the native-machine compiles of unit \p I has after the
  /// compiler: -fnative-machine and the native target.
  std::vector<std::string> nativeFirst(size_t I) const {
    std::vector<std::string> First{"-fnative-machine"};
    addNativeTarget(First, Cmds[I]);
    return First;
  }

  bool scanUnits() {
    Units.resize(Cmds.size());
    for (size_t I = 0; I != Cmds.size(); ++I)
      if (!S.scan(forScan(Cmds[I]), Cmds[I].Directory, Units[I], nativeFirst(I),
                  Targets[TargetOf[I]].NativeCompileOptions))
        return false;
    return true;
  }

  // The machines.

  /// The native machine, whether the build is a cross build, and the
  /// runtime native code is compiled against.
  bool findMachines() {
    if (!Cmds.empty()) {
      std::vector<std::string> Flags;
      if (!findNativeMachine(Flags))
        return false;
      findRuntimePath(Flags);
    }
    Windows = NativeTriple.isOSWindows();
    return true;
  }

  /// The native machine, from the target options of the compiles; \p Flags
  /// is set to the options that decided it. Each distinct set of target
  /// options is asked: compiles of targets that do not use gcpp may lack
  /// -fnative-target= (GCPP_NATIVE_TARGET). The first set whose triple
  /// changes with -fnative-machine decides, else the first; sets that name
  /// the native target (-fnative-target=) are asked first.
  bool findNativeMachine(std::vector<std::string> &Flags) {
    std::vector<const CompileCommand *> Order;
    for (const CompileCommand &Cmd : Cmds)
      Order.push_back(&Cmd);
    std::stable_partition(
        Order.begin(), Order.end(), [](const CompileCommand *C) {
          return hasOption(C->CommandLine, options::OPT_fnative_target_EQ);
        });
    std::set<std::vector<std::string>> Asked;
    for (const CompileCommand *Cmd : Order) {
      std::vector<std::string> G = targetFlags(*Cmd);
      if (!Asked.insert(G).second)
        continue;
      std::vector<std::string> N = G;
      N.push_back("-fnative-machine");
      std::optional<DriverAnswer> PA = askDriver(Cmd->CommandLine[0], G);
      std::optional<DriverAnswer> NA = askDriver(Cmd->CommandLine[0], N);
      if (!PA || !NA) {
        Errs << "the driver '" << Cmd->CommandLine[0]
             << "' rejects the target options of a compile\n";
        return false;
      }
      bool Differs = PA->Triple != NA->Triple;
      if (Asked.size() == 1 || Differs) {
        Flags = G;
        Cross = Differs;
        NativeTriple = llvm::Triple(NA->Triple);
        NativeTargetArg.clear();
        forEachOption(
            G, llvm::opt::Visibility(options::ClangOption),
            [&](const llvm::opt::Arg &A, ArrayRef<std::string> W) {
              if (A.getOption().matches(options::OPT_fnative_target_EQ))
                NativeTargetArg = llvm::join(W, "");
            });
      }
      if (Differs)
        break;
    }
    return true;
  }

  /// The directory of the C++ runtime of the native machine with the target
  /// options \p Flags, unless it is the one this process runs with.
  void findRuntimePath(const std::vector<std::string> &Flags) {
    bool LibCxx = llvm::is_contained(Flags, "-stdlib=libc++");
    std::string Lib = NativeTriple.isOSDarwin()    ? "libc++.1.dylib"
                      : NativeTriple.isOSWindows() ? ""
                      : LibCxx                     ? "libc++.so.1"
                                                   : "libstdc++.so.6";
    if (Lib.empty())
      return;
    std::vector<std::string> Q = Flags;
    Q.push_back("-fnative-machine");
    std::optional<DriverAnswer> A =
        askDriver(Cmds.front().CommandLine[0], Q, Lib);
    if (!A || !llvm::sys::path::is_absolute(A->File))
      return;
    SmallString<256> RealDir;
    if (!llvm::sys::fs::real_path(llvm::sys::path::parent_path(A->File),
                                  RealDir) &&
        std::string(RealDir) != ownRuntimeDir(Lib))
      RuntimePath.push_back(gcpp::planFile(RealDir, "/"));
  }

  /// Whether \p S of native-link is a DLL: a shared library's runtime
  /// location (the CMake package gives an imported target's beside its
  /// import library). It is not linked: its directory is where the compiler
  /// finds it (-fnative-library-dir=, dllDirs).
  bool isRuntimeOnly(StringRef S) const {
    return Windows && S.size() > 4 && S.take_back(4).equals_insensitive(".dll");
  }

  // The native copies.

  size_t indexOf(StringRef Target) { return TargetIndex[Target]; }

  /// The targets \p T reaches through links, nearest first; \p T first with
  /// \p WithSelf.
  std::vector<size_t> reachedByLinks(size_t T, bool WithSelf) {
    std::vector<size_t> Queue;
    std::set<size_t> Seen{T};
    auto Visit = [&](size_t X) {
      for (const std::string &Ln : Targets[X].Links)
        if (Seen.insert(indexOf(Ln)).second)
          Queue.push_back(indexOf(Ln));
    };
    if (WithSelf)
      Queue.push_back(T);
    else
      Visit(T);
    for (size_t Q = 0; Q != Queue.size(); ++Q)
      Visit(Queue[Q]);
    return Queue;
  }

  /// The project targets that get a native copy: those named in native-link
  /// and what they reach through links, in a cross build; in a build for
  /// the program's machine, those whose build waits for the native step: a
  /// target whose compiles, or those of a target it reaches through links,
  /// load native code.
  bool findNativeCopies() {
    std::vector<bool> Loads(Targets.size(), false);
    for (size_t I = 0; I != Cmds.size(); ++I) {
      llvm::opt::InputArgList Args;
      for (const DriverArg &D : driverArgs(Cmds[I].CommandLine, Args))
        if (isLoadArg(D, LoadDir, Cmds[I].Directory))
          Loads[TargetOf[I]] = true;
    }
    auto WaitsForNative = [&](size_t T) {
      return llvm::any_of(reachedByLinks(T, /*WithSelf=*/true),
                          [&](size_t X) { return Loads[X]; });
    };
    std::vector<size_t> Todo;
    for (const TargetDesc &D : Targets)
      for (const TargetDesc::Item &I : D.NativeLink) {
        if (I.Target.empty())
          continue;
        size_t R = indexOf(I.Target);
        if (Targets[R].Kind == "executable") {
          Errs << "target '" << D.Name << "' cannot native-link executable '"
               << I.Target << "'\n";
          return false;
        }
        if (Cross || WaitsForNative(R))
          Todo.push_back(R);
      }
    HasCopy.assign(Targets.size(), false);
    while (!Todo.empty()) {
      size_t T = Todo.back();
      Todo.pop_back();
      if (HasCopy[T] || Targets[T].Kind == "interface")
        continue;
      HasCopy[T] = true;
      for (const std::string &L : Targets[T].Links)
        Todo.push_back(indexOf(L));
    }
    return true;
  }

  // The needed compiles.

  /// Which compiles are needed: every first compile; from the roots (the
  /// second compile of every unit with a native version, the third compiles
  /// of the native copies), what each needed native-machine compile imports.
  /// An import gives the target version; a name no unit provides is an
  /// imported module of the unit's target, or an error.
  bool findNeededCompiles() {
    for (size_t I = 0; I != Units.size(); ++I)
      if (Units[I].K == Unit::Interface || Units[I].K == Unit::Partition)
        ByModule[Units[I].Base].push_back(I);
    Needed.assign(Units.size(), std::array<bool, 3>{true, false, false});
    for (size_t I = 0; I != Units.size(); ++I) {
      // The standard library's modules are compiled by the build system's
      // own mechanism (CMake's import std), for the program; the native
      // machine's are compiled from the library's sources as imported
      // modules.
      if (gcpp::isStdModule(Units[I].Base))
        continue;
      if (Units[I].has(NativeVersion))
        Todo.push_back({I, 1});
      if (HasCopy[TargetOf[I]])
        Todo.push_back({I, 2});
    }
    drain();
    if (!OK)
      return false;
    // Imports grows while its modules are scanned.
    for (size_t K = 0; K != Imports.size(); ++K)
      if (!scanImport(K))
        return false;
    return true;
  }

  /// Marks the compiles in Todo needed, and what they import.
  void drain() {
    while (!Todo.empty()) {
      auto [U, V] = Todo.back();
      Todo.pop_back();
      if (Needed[U][V])
        continue;
      Needed[U][V] = true;
      const VersionScan *Scan = scanOf(U, V);
      if (!Scan) {
        OK = false;
        continue;
      }
      for (const Import &Imp : Scan->Imports)
        require(Imp.Name, U, V, TargetOf[U]);
    }
  }

  /// The scan of compile \p V of unit \p U; the third compile's is made when
  /// first asked for.
  const VersionScan *scanOf(size_t U, size_t V) {
    Unit &Un = Units[U];
    if (Variants[V].NV || !Variants[V].NM)
      return &Un.V[Variants[V].NV ? NativeVersion : TargetVersion];
    if (!Un.TargetForNative &&
        !S.scanTargetForNative(forScan(Cmds[U]), Cmds[U].Directory, Un,
                               nativeFirst(U),
                               Targets[TargetOf[U]].NativeCompileOptions))
      return nullptr;
    return &*Un.TargetForNative;
  }

  /// Resolves \p Name, required by compile \p V of unit \p U (or by an
  /// imported module that compile requires) in target \p T: the units of
  /// the module, or a module imported for the native machine.
  void require(StringRef Name, size_t U, size_t V, size_t T) {
    if (!gcpp::isStdModule(Name) && requireUnits(Name, U, V))
      return;
    // An imported module, by the name native-machine compiles require.
    std::string Key = requiredName(Name, "", false, true);
    if (ImportIndex.count(Key))
      return;
    for (const auto &[IName, Source] : Targets[T].Imported)
      if (IName == Name) {
        addImport(Key, Name, Source, {}, U, V);
        return;
      }
    // The standard library's own modules, from its sources.
    std::string Why;
    if (gcpp::isStdModule(Name)) {
      std::vector<std::string> B = baseOf(U), Flags;
      std::string Source = stdModuleSource(
          B.front(), std::vector<std::string>(B.begin() + 1, B.end()), Name,
          Why, Flags);
      if (!Source.empty()) {
        addImport(Key, Name, Source, std::move(Flags), U, V);
        return;
      }
    }
    Errs << "module '" << Name << "' not found, imported by "
         << (V == 1 ? "native code in '" : "the native-machine compile of '")
         << Units[U].Source << "' of target '" << Targets[T].Name << "'\n";
    if (!Why.empty())
      Errs << "  note: " << Why << "\n";
    OK = false;
  }

  /// Needs the native-machine compiles of the units of the module of
  /// \p Name that its import by compile \p V of unit \p U gives: the target
  /// version, or the importer's for a partition of its own module. False if
  /// no unit provides that module.
  bool requireUnits(StringRef Name, size_t U, size_t V) {
    StringRef Base = Name.split(':').first;
    auto It = ByModule.find(Base);
    if (It == ByModule.end())
      return false;
    bool IV = Name.contains(':') && Units[U].Base == Base && Variants[V].NV;
    Version Ver = IV ? NativeVersion : TargetVersion;
    for (size_t W : It->second)
      if (Units[W].has(Ver))
        Todo.push_back({W, variantOf(IV, true)});
    // Implementation units go with their module's version.
    for (size_t W = 0; W != Units.size(); ++W)
      if (Units[W].K == Unit::Implementation && Units[W].Base == Base &&
          Units[W].has(Ver))
        Todo.push_back({W, variantOf(IV, true)});
    return true;
  }

  void addImport(const std::string &Key, StringRef Name, StringRef Source,
                 std::vector<std::string> Flags, size_t U, size_t V) {
    ImportIndex[Key] = Imports.size();
    PlannedImport P;
    P.Name = Key;
    P.Source = Source.str();
    P.Flags = std::move(Flags);
    P.Output = in("imported/" + Name.str() + "@for-native.pcm");
    Imports.push_back(std::move(P));
    ImportFrom.push_back({U, V});
  }

  /// The command an imported module's compile starts with: that of the
  /// native-machine compiles of unit \p U.
  std::vector<std::string> baseOf(size_t U) const {
    std::string Object;
    std::vector<std::string> B{Cmds[U].CommandLine.front(), "-fnative-machine"};
    addNativeTarget(B, Cmds[U]);
    llvm::append_range(B, keptArgs(Cmds[U], LoadDir, true, Object));
    llvm::append_range(B, Targets[TargetOf[U]].NativeCompileOptions);
    return B;
  }

  /// Scans imported module \p K; what it requires is followed as for units
  /// (and may need more compiles).
  bool scanImport(size_t K) {
    size_t U = ImportFrom[K].first;
    ImportBase.push_back(baseOf(U));
    CompileCommand SC;
    SC.Directory = Cmds[U].Directory;
    SC.Filename = Imports[K].Source;
    SC.CommandLine = ImportBase[K];
    llvm::append_range(SC.CommandLine, Imports[K].Flags);
    // A module interface, whatever its extension (libstdc++'s std.cc).
    for (StringRef A : {"-x", "c++-module", "-c"})
      SC.CommandLine.push_back(A.str());
    SC.CommandLine.push_back(Imports[K].Source);
    SC.CommandLine.push_back("-o");
    SC.CommandLine.push_back(Imports[K].Output + ".o");
    Unit IU;
    if (!S.scan(forScan(SC), SC.Directory, IU))
      return false;
    llvm::StringSet<> Seen;
    for (const Import &Imp : IU.V[TargetVersion].Imports) {
      std::string N = requiredName(Imp.Name, IU.Module, false, true);
      if (Seen.insert(N).second)
        Imports[K].Requires.push_back(N);
      require(Imp.Name, U, 2, TargetOf[U]);
    }
    drain();
    return OK;
  }

  // The compiles.

  PlannedCompile &compileOf(size_t I, size_t V) { return Plan[3 * I + V]; }

  /// The three compiles of every unit, with the outputs of the needed ones.
  void planCompiles() {
    for (size_t I = 0; I != Cmds.size(); ++I) {
      const Unit &Un = Units[I];
      bool Interface = Un.K == Unit::Interface || Un.K == Unit::Partition;
      std::string Object;
      keptArgs(Cmds[I], LoadDir, false, Object);
      StringRef Ext = llvm::sys::path::extension(Object);
      std::string Stem = StringRef(Object).drop_back(Ext.size()).str();
      for (size_t V = 0; V != 3; ++V) {
        PlannedCompile P;
        P.File = gcpp::planFile(Cmds[I].Filename, Cmds[I].Directory);
        P.V = &Variants[V];
        P.Needed = Needed[I][V];
        if (P.Needed && Interface)
          P.Provides = Un.Module + gcpp::nameSuffix(P.V->NV, P.V->NM).str();
        if (V != 0 && P.Needed) {
          P.A.Outputs.push_back(Stem + "." + P.V->Suffix.str() + Ext.str());
          if (Interface) {
            P.A.Outputs.push_back(Stem + "." + P.V->Suffix.str() + ".pcm");
            ModuleFileOf[providedKey(TargetOf[I], *P.Provides)] =
                P.A.Outputs.back();
            ModuleFileOfAny.try_emplace(*P.Provides, P.A.Outputs.back());
          }
        }
        Plan.push_back(std::move(P));
      }
    }
    for (size_t I = 0; I != Cmds.size(); ++I)
      for (size_t V = 0; V != 3; ++V)
        if (compileOf(I, V).Needed)
          addRequires(I, V);
  }

  /// What needed compile \p V of unit \p I requires, each once.
  void addRequires(size_t I, size_t V) {
    PlannedCompile &P = compileOf(I, V);
    const Unit &Un = Units[I];
    llvm::StringSet<> Seen;
    auto Add = [&](std::string N) {
      if (Seen.insert(N).second)
        P.Requires.push_back(std::move(N));
    };
    if (Un.K == Unit::Implementation)
      Add(Un.Base + gcpp::nameSuffix(P.V->NV, P.V->NM).str());
    for (const Import &Imp : scanOf(I, V)->Imports)
      Add(requiredName(Imp.Name, Un.Module, P.V->NV, P.V->NM));
  }

  /// The module file of the required name \p R for a compile of target
  /// \p T: a planned compile's of that target, else of the target that
  /// compiles the module (a target importing another target's module), else
  /// an imported module's; empty if none has it.
  std::string moduleFileOf(size_t T, const std::string &R) const {
    std::string MF = ModuleFileOf.lookup(providedKey(T, R));
    if (MF.empty())
      MF = ModuleFileOfAny.lookup(R);
    if (MF.empty())
      if (auto It = ImportIndex.find(R); It != ImportIndex.end())
        MF = Imports[It->second].Output;
    return MF;
  }

  // The native libraries.

  /// The file of the shared library \p Name in the plan's native directory.
  std::string sharedLibrary(StringRef Name) const {
    if (Windows)
      return in("native/" + Name.str() + ".dll");
    return in("native/lib" + Name.str() +
              (NativeTriple.isOSDarwin() ? ".dylib" : ".so"));
  }

  /// What links the shared library \p Name: on Windows its import library.
  std::string sharedLinkInput(StringRef Name) const {
    return Windows ? in("native/" + Name.str() + ".lib") : sharedLibrary(Name);
  }

  /// The native library and native copy of each target, and their objects:
  /// the library has every second and third compile of the target, the copy
  /// its third compiles.
  void planLibraries() {
    size_t N = Targets.size();
    for (std::vector<std::string> *Files :
         {&LibFile, &LibLinkInput, &CopyFile, &CopyLinkInput})
      Files->resize(N);
    LibObjects.resize(N);
    CopyObjects.resize(N);
    for (size_t I = 0; I != Cmds.size(); ++I) {
      size_t T = TargetOf[I];
      for (size_t V = 1; V != 3; ++V) {
        const PlannedCompile &P = compileOf(I, V);
        if (!P.Needed)
          continue;
        LibObjects[T].push_back(P.A.Outputs.front());
        if (V == 2 && HasCopy[T])
          CopyObjects[T].push_back(P.A.Outputs.front());
      }
    }
    for (size_t T = 0; T != N; ++T) {
      const std::string &Name = Targets[T].Name;
      if (!LibObjects[T].empty()) {
        LibFile[T] = sharedLibrary(Name + ".native");
        LibLinkInput[T] = sharedLinkInput(Name + ".native");
      }
      if (!HasCopy[T])
        continue;
      if (Targets[T].Kind == "shared") {
        CopyFile[T] = sharedLibrary(Name + ".native-copy");
        CopyLinkInput[T] = sharedLinkInput(Name + ".native-copy");
      } else {
        CopyFile[T] = NativeTriple.isWindowsMSVCEnvironment()
                          ? in("native/" + Name + ".native-copy.lib")
                          : in("native/lib" + Name + ".native-copy.a");
        CopyLinkInput[T] = CopyFile[T];
      }
    }
  }

  /// Windows has no run paths: the compiler is told where the DLLs the
  /// native library of \p X needs are (-fnative-library-dir=): the plan's
  /// native directory, and the directories of the other libraries its
  /// native link names (a DLL is looked for next to its import library).
  void dllDirs(size_t X, std::vector<std::string> &Dirs) {
    if (!Windows)
      return;
    appendUnique(Dirs, in("native"));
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
      if (I.Target.empty()) {
        Dir = DirOf[S++];
      } else {
        size_t R = indexOf(I.Target);
        if (!HasCopy[R] && Targets[R].File)
          Dir = llvm::sys::path::parent_path(*Targets[R].File).str();
      }
      if (!Dir.empty())
        appendUnique(Dirs, Dir);
    }
  }

  /// The load arguments of target \p T: the native libraries of it and of
  /// what it reaches through links.
  std::vector<std::string> loadOf(size_t T) {
    std::vector<std::string> L, Dirs;
    for (size_t X : reachedByLinks(T, /*WithSelf=*/true))
      if (!LibFile[X].empty()) {
        L.push_back("-fnative-macro-lib=" + LibFile[X]);
        dllDirs(X, Dirs);
      }
    if (L.empty())
      return L;
    L.push_back("-fnative-module-dir=" + in("native-modules"));
    for (const std::string &D : Dirs)
      L.push_back("-fnative-library-dir=" + D);
    return L;
  }

  /// The native libraries the native-machine compiles of target \p T load:
  /// those of what it reaches through links.
  void nativeLoads(size_t T, std::vector<std::string> &Libs,
                   std::vector<std::string> &Dirs) {
    for (size_t X : reachedByLinks(T, /*WithSelf=*/false))
      if (!LibFile[X].empty()) {
        appendUnique(Libs, LibFile[X]);
        dllDirs(X, Dirs);
      }
  }

  // The step libraries. The plan step builds native versions in import
  // order. A native-machine compile that imports a module of its own target
  // which has a native version, or imports one that has, loads that
  // module's step library: the module's native-machine objects, linked
  // before the compile with the step libraries of the modules of the target
  // it imports. So a call of a native_eval function of the same target runs
  // while the target's own native library is not linked yet. A module's own
  // units (its implementation units and partitions) need none of it: they
  // see its native version directly.

  StringRef primaryOf(size_t I) const {
    return StringRef(Units[I].K == Unit::Implementation ? Units[I].Base
                                                        : Units[I].Module)
        .split(':')
        .first;
  }

  /// The units of other modules of its own target that compile \p V of unit
  /// \p I imports.
  std::vector<size_t> sameTargetImports(size_t I, size_t V) {
    std::vector<size_t> Out;
    for (const std::string &R : compileOf(I, V).Requires)
      if (auto It = ProvidedBy.find(providedKey(TargetOf[I], R));
          It != ProvidedBy.end() && It->second != I &&
          primaryOf(It->second) != primaryOf(I) &&
          !llvm::is_contained(Out, It->second))
        Out.push_back(It->second);
    return Out;
  }

  /// The same-target imports of the needed native-machine compiles of \p I.
  std::vector<size_t> stepImports(size_t I) {
    std::vector<size_t> Out;
    for (size_t V = 1; V != 3; ++V)
      if (compileOf(I, V).Needed)
        for (size_t J : sameTargetImports(I, V))
          if (!llvm::is_contained(Out, J))
            Out.push_back(J);
    return Out;
  }

  /// Whether unit \p J has a native version, or imports one of its target
  /// that has.
  bool hasNative(size_t J) {
    if (HasNativeMemo[J] >= 0)
      return HasNativeMemo[J];
    HasNativeMemo[J] = 0;
    bool R = compileOf(J, 1).Needed;
    for (size_t K : stepImports(J))
      R |= hasNative(K);
    HasNativeMemo[J] = R;
    return R;
  }

  void markStep(size_t J) {
    if (HasStep[J])
      return;
    HasStep[J] = true;
    for (size_t K : stepImports(J))
      markStep(K);
  }

  void planStepLibraries() {
    for (size_t I = 0; I != Cmds.size(); ++I)
      for (size_t V = 1; V != 3; ++V)
        if (const PlannedCompile &P = compileOf(I, V); P.Needed && P.Provides)
          ProvidedBy[providedKey(TargetOf[I], *P.Provides)] = I;
    HasNativeMemo.assign(Cmds.size(), -1);
    HasStep.assign(Cmds.size(), false);
    for (size_t I = 0; I != Cmds.size(); ++I)
      for (size_t V = 1; V != 3; ++V)
        if (compileOf(I, V).Needed)
          for (size_t J : sameTargetImports(I, V))
            if (hasNative(J))
              markStep(J);
    StepFile.resize(Cmds.size());
    StepLinkInput.resize(Cmds.size());
    for (size_t J = 0; J != Cmds.size(); ++J) {
      if (!HasStep[J])
        continue;
      std::string N =
          Targets[TargetOf[J]].Name + "." + Units[J].Module + ".step";
      std::replace(N.begin(), N.end(), ':', '-');
      StepFile[J] = sharedLibrary(N);
      StepLinkInput[J] = sharedLinkInput(N);
    }
  }

  // The commands of the compiles.

  void planNativeCompileCommands() {
    for (size_t I = 0; I != Cmds.size(); ++I) {
      compileOf(I, 0).Command = Cmds[I].CommandLine;
      std::vector<std::string> TargetLibs, TargetDirs;
      nativeLoads(TargetOf[I], TargetLibs, TargetDirs);
      for (size_t V = 1; V != 3; ++V)
        if (compileOf(I, V).Needed)
          planNativeCompile(I, V, TargetLibs, TargetDirs);
    }
  }

  /// The command of needed native-machine compile \p V of unit \p I, which
  /// loads \p Libs (and the step libraries of what it imports of its
  /// target).
  void planNativeCompile(size_t I, size_t V, std::vector<std::string> Libs,
                         std::vector<std::string> Dirs) {
    PlannedCompile &P = compileOf(I, V);
    for (size_t J : sameTargetImports(I, V))
      if (HasStep[J] && hasNative(J)) {
        appendUnique(Libs, StepFile[J]);
        if (Windows)
          appendUnique(Dirs, in("native"));
      }
    std::vector<std::string> C{Cmds[I].CommandLine.front()};
    if (P.V->NV)
      C.push_back("-fmodule-version=native");
    C.push_back("-fnative-machine");
    addNativeTarget(C, Cmds[I]);
    bool Interface = P.A.Outputs.size() > 1;
    if (Interface && driver::types::lookupTypeForExtension(
                         llvm::sys::path::extension(P.File).drop_front()) !=
                         driver::types::TY_CXXModule) {
      // An interface the driver does not know by its extension (.ixx,
      // .mpp): CMake says this in the module map, which the plan drops.
      C.push_back("-x");
      C.push_back("c++-module");
    }
    std::string Object;
    llvm::append_range(C, keptArgs(Cmds[I], LoadDir, false, Object));
    llvm::append_range(C, Targets[TargetOf[I]].NativeCompileOptions);
    C.push_back("-o");
    C.push_back(P.A.Outputs[0]);
    if (Interface) {
      C.push_back("-fmodule-output=" + P.A.Outputs[1]);
      // A native interface compile copies its module file there.
      if (P.V->NV)
        C.push_back("-fnative-module-dir=" + in("native-modules"));
    }
    P.A.Inputs.push_back(P.File);
    addModuleFiles(TargetOf[I], P.Requires, C, P.A.Inputs);
    // The load arguments of the links, in their order.
    P.A.Order.emplace();
    for (const std::string &L : Libs) {
      C.push_back("-fnative-macro-lib=" + L);
      P.A.Order->push_back(L);
    }
    if (!Libs.empty())
      C.push_back("-fnative-module-dir=" + in("native-modules"));
    for (const std::string &D : Dirs)
      C.push_back("-fnative-library-dir=" + D);
    P.A.Depfile = P.A.Outputs[0] + ".d";
    addDepfile(P.A.Depfile, C);
    P.A.Command = std::move(C);
  }

  /// The module file of each of \p Requires that has one for a compile of
  /// target \p T, given to \p C and added to \p Inputs.
  void addModuleFiles(size_t T, ArrayRef<std::string> Requires,
                      std::vector<std::string> &C,
                      std::vector<std::string> &Inputs) const {
    for (const std::string &R : Requires) {
      std::string MF = moduleFileOf(T, R);
      if (MF.empty())
        continue;
      C.push_back("-fmodule-file=" + R + "=" + MF);
      Inputs.push_back(MF);
    }
  }

  static void addDepfile(const std::string &Depfile,
                         std::vector<std::string> &C) {
    C.push_back("-MD");
    C.push_back("-MF");
    C.push_back(Depfile);
  }

  /// The imported modules' compiles: the command of the first compile that
  /// requires each, for its source.
  void planImportCompiles() {
    for (size_t K = 0; K != Imports.size(); ++K) {
      PlannedImport &M = Imports[K];
      std::vector<std::string> C = ImportBase[K];
      llvm::append_range(C, M.Flags);
      for (StringRef A : {"--precompile", "-x", "c++-module"})
        C.push_back(A.str());
      C.push_back(M.Source);
      C.push_back("-o");
      C.push_back(M.Output);
      M.A.Inputs.push_back(M.Source);
      addModuleFiles(TargetOf[ImportFrom[K].first], M.Requires, C, M.A.Inputs);
      M.A.Depfile = M.Output + ".d";
      addDepfile(M.A.Depfile, C);
      M.A.Command = std::move(C);
      M.A.Outputs.push_back(M.Output);
    }
  }

  // The links.

  /// A DLL exports only what it declares: native libraries and copies
  /// export every definition, so the compiler's generated entries (and what
  /// links a copy) reach their functions. The MSVC link writes the import
  /// library \p Imp next to the DLL; the mingw one is asked to.
  void windowsDll(std::vector<std::string> &C, const std::string &Imp) const {
    if (!Windows)
      return;
    C.push_back("-Wl,-export-all-symbols");
    if (!NativeTriple.isWindowsMSVCEnvironment())
      C.push_back("-Wl,--out-implib," + Imp);
  }

  /// Run paths: the plan's native directory, and the directories of the
  /// other shared libraries of \p Items, so the loader finds them when the
  /// compiler loads the library.
  void rpath(std::vector<std::string> &C, ArrayRef<std::string> Items) const {
    if (Windows)
      return;
    std::vector<std::string> Dirs{in("native")};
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
  }

  /// What linking the native copy of \p T brings: the copy, and for a copy
  /// that is not a shared library the copies of its links and its link
  /// items.
  void copyItems(size_t T, std::vector<std::string> &Out,
                 std::set<size_t> &Seen) {
    if (!Seen.insert(T).second)
      return;
    if (!CopyLinkInput[T].empty())
      Out.push_back(CopyLinkInput[T]);
    if (Targets[T].Kind == "shared")
      return;
    for (const std::string &Ln : Targets[T].Links)
      copyItems(indexOf(Ln), Out, Seen);
    llvm::append_range(Out, Targets[T].Link);
  }

  /// What the native copy of \p T links: the copies of its links and its
  /// link items.
  std::vector<std::string> copyLinkItems(size_t T) {
    std::vector<std::string> Items;
    std::set<size_t> Seen{T};
    for (const std::string &Ln : Targets[T].Links)
      copyItems(indexOf(Ln), Items, Seen);
    llvm::append_range(Items, Targets[T].Link);
    return Items;
  }

  /// The native libraries of the links of \p T, or of what they link when
  /// they have none, each once.
  void libsOfLinks(size_t T, std::vector<std::string> &Out,
                   std::set<size_t> &Seen) {
    for (const std::string &Ln : Targets[T].Links) {
      size_t X = indexOf(Ln);
      if (!Seen.insert(X).second)
        continue;
      if (!LibLinkInput[X].empty())
        appendUnique(Out, LibLinkInput[X]);
      else
        libsOfLinks(X, Out, Seen);
    }
  }

  /// The start of the links of target \p T, from its first compile
  /// \p First: the compiler, the target options and the native machine.
  std::vector<std::string> linkHead(const CompileCommand &First) const {
    std::vector<std::string> Head{First.CommandLine.front()};
    llvm::append_range(Head, targetFlags(First));
    Head.push_back("-fnative-machine");
    addNativeTarget(Head, First);
    return Head;
  }

  /// The link of a shared library of target \p T: \p Objects and the link
  /// items \p Items (files and flags) after \p Head, then \p Options, into
  /// \p File; \p LinkInput is what links it (\p File, or on Windows its
  /// import library).
  PlannedLink sharedLink(size_t T, StringRef Kind,
                         const std::vector<std::string> &Head,
                         ArrayRef<std::string> Objects,
                         ArrayRef<std::string> Items,
                         ArrayRef<std::string> Options, const std::string &File,
                         const std::string &LinkInput) const {
    PlannedLink L;
    L.Target = Targets[T].Name;
    L.Kind = Kind.str();
    std::vector<std::string> C = Head;
    C.push_back("-shared");
    for (const std::string &O : Objects) {
      C.push_back(O);
      L.A.Inputs.push_back(O);
    }
    filesOf(Items, L.A.Inputs);
    llvm::append_range(C, Items);
    llvm::append_range(C, Options);
    rpath(C, Items);
    windowsDll(C, LinkInput);
    C.push_back("-o");
    C.push_back(File);
    L.A.Outputs.push_back(File);
    if (LinkInput != File)
      L.A.Outputs.push_back(LinkInput);
    L.A.Command = std::move(C);
    return L;
  }

  PlannedLink copyLink(size_t T, const std::vector<std::string> &Head) {
    if (Targets[T].Kind == "shared")
      return sharedLink(T, "copy-shared", Head, CopyObjects[T],
                        copyLinkItems(T), {}, CopyFile[T], CopyLinkInput[T]);
    PlannedLink L;
    L.Target = Targets[T].Name;
    L.Kind = "copy-static";
    std::vector<std::string> C = Head;
    C.push_back("--emit-static-lib");
    for (const std::string &O : CopyObjects[T]) {
      C.push_back(O);
      L.A.Inputs.push_back(O);
    }
    C.push_back("-o");
    C.push_back(CopyFile[T]);
    L.A.Outputs.push_back(CopyFile[T]);
    L.A.Command = std::move(C);
    return L;
  }

  /// The link items native-link of \p T gives: its strings (not the DLLs),
  /// and for its project targets their copies or their files.
  bool addNativeLinkItems(size_t T, std::vector<std::string> &Items) {
    for (const TargetDesc::Item &I : Targets[T].NativeLink) {
      if (I.Target.empty()) {
        if (!isRuntimeOnly(I.Str))
          Items.push_back(I.Str);
        continue;
      }
      size_t R = indexOf(I.Target);
      if (HasCopy[R]) {
        std::set<size_t> Seen;
        copyItems(R, Items, Seen);
      } else if (Targets[R].File) {
        Items.push_back(*Targets[R].File);
      } else {
        Errs << "native-link target '" << I.Target << "' of target '"
             << Targets[T].Name << "' has no file to link\n";
        return false;
      }
    }
    return true;
  }

  /// The links of the native library of \p T and, before it, of its step
  /// libraries.
  bool planNativeLinks(size_t T, const std::vector<std::string> &Head) {
    const TargetDesc &D = Targets[T];
    // Its third compiles need what the target's copy links.
    std::vector<std::string> Items;
    if (HasCopy[T])
      Items = copyLinkItems(T);
    if (!addNativeLinkItems(T, Items))
      return false;
    std::set<size_t> Seen{T};
    libsOfLinks(T, Items, Seen);
    for (size_t J = 0; J != Cmds.size(); ++J) {
      if (!HasStep[J] || TargetOf[J] != T)
        continue;
      std::vector<std::string> Objects;
      for (size_t V = 1; V != 3; ++V)
        if (const PlannedCompile &P = compileOf(J, V); P.Needed)
          Objects.push_back(P.A.Outputs.front());
      std::vector<std::string> StepItems;
      for (size_t K : stepImports(J))
        StepItems.push_back(StepLinkInput[K]);
      llvm::append_range(StepItems, Items);
      Links.push_back(sharedLink(T, "step", Head, Objects, StepItems,
                                 D.NativeLinkOptions, StepFile[J],
                                 StepLinkInput[J]));
    }
    Links.push_back(sharedLink(T, "native", Head, LibObjects[T], Items,
                               D.NativeLinkOptions, LibFile[T],
                               LibLinkInput[T]));
    return true;
  }

  /// The links: per target, its native copy, then its step libraries and
  /// its native library.
  bool planLinks() {
    for (size_t T = 0; T != Targets.size(); ++T) {
      auto First = llvm::find(TargetOf, T);
      if (First == TargetOf.end())
        continue;
      std::vector<std::string> Head = linkHead(Cmds[First - TargetOf.begin()]);
      if (HasCopy[T])
        Links.push_back(copyLink(T, Head));
      if (!LibFile[T].empty() && !planNativeLinks(T, Head))
        return false;
    }
    return true;
  }

  /// Whether the native step's actions have no cycle: a native library
  /// whose link reaches a native copy whose compiles load that library.
  bool checkCycles() {
    ActionGraph G;
    for (size_t C = 0; C != Plan.size(); ++C)
      if (Plan[C].Needed && Plan[C].V->NM)
        G.add(Plan[C].A, "the compile of " + Plan[C].File +
                             " for the native machine (target '" +
                             Targets[TargetOf[C / 3]].Name + "')");
    for (const PlannedImport &M : Imports)
      G.add(M.A, "the compile of imported module " + M.Name);
    for (const PlannedLink &L : Links)
      G.add(L.A, (L.Kind == "native" ? "the native library of '"
                  : L.Kind == "step" ? "a step library of '"
                                     : "the native copy of '") +
                     L.Target + "'");
    return G.acyclic(Errs);
  }

  // The output.

  std::string planJson() {
    PlanWriter W;
    W.open('{');
    W.key("version");
    W.raw("1");
    W.field("dir", Dir);
    W.key("cross");
    W.raw(Cross ? "true" : "false");
    W.key("compiles");
    W.open('[');
    for (const PlannedCompile &P : Plan)
      writeCompile(W, P);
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
    for (const PlannedLink &L : Links)
      writeLink(W, L);
    W.close(']');
    W.key("targets");
    W.open('[');
    for (size_t T = 0; T != Targets.size(); ++T) {
      W.item();
      W.open('{');
      W.field("name", Targets[T].Name);
      W.field("load", loadOf(T));
      W.close('}');
    }
    W.close(']');
    W.field("runtime-path", RuntimePath);
    W.close('}');
    return W.Text + "\n";
  }

  static void writeCompile(PlanWriter &W, const PlannedCompile &P) {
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

  static void writeLink(PlanWriter &W, const PlannedLink &L) {
    W.item();
    W.open('{');
    W.field("target", L.Target);
    W.field("kind", L.Kind);
    W.field("inputs", L.A.Inputs);
    W.field("outputs", L.A.Outputs);
    W.field("command", L.A.Command);
    W.close('}');
  }

  /// plan.d: plan.json depends on the files the scans read, the database
  /// and targets.json; not on what the plan step writes itself (the load
  /// files), which would be a cycle.
  std::string planDeps(StringRef DatabasePath, StringRef TargetsPath,
                       StringRef CWD) const {
    std::set<std::string> Deps = S.deps();
    Deps.insert(gcpp::planFile(DatabasePath, CWD));
    Deps.insert(gcpp::planFile(TargetsPath, CWD));
    std::string D = makeEscape(in("plan.json")) + ":";
    for (const std::string &F : Deps)
      if (!StringRef(F).starts_with(LoadDir))
        D += " \\\n  " + makeEscape(F);
    return D + "\n";
  }

  /// Removes the stale native module files: only those of needed compiles
  /// stay.
  void pruneNativeModules() const {
    llvm::StringSet<> Keep;
    for (const PlannedCompile &P : Plan)
      if (P.Needed && P.V->NV && P.V->NM && P.Provides)
        Keep.insert(gcpp::nativeModuleFileName(*P.Provides));
    std::error_code EC;
    for (llvm::sys::fs::directory_iterator It(in("native-modules"), EC), End;
         !EC && It != End; It.increment(EC)) {
      StringRef Name = llvm::sys::path::filename(It->path());
      if (Name.ends_with(".pcm") && !Keep.contains(Name))
        llvm::sys::fs::remove(It->path());
    }
  }

  llvm::raw_ostream &Errs;
  std::string Dir, LoadDir;
  Scanner S;
  bool OK = true;

  std::vector<TargetDesc> Targets;
  llvm::StringMap<size_t> TargetIndex;
  /// The database entry of each unit, and its target.
  std::vector<CompileCommand> Cmds;
  std::vector<size_t> TargetOf;
  std::vector<Unit> Units;

  bool Cross = false, Windows = false;
  llvm::Triple NativeTriple{llvm::sys::getProcessTriple()};
  std::vector<std::string> RuntimePath;
  std::string NativeTargetArg;
  std::vector<bool> HasCopy;

  /// The units of each module with an interface, by the primary module.
  llvm::StringMap<std::vector<size_t>> ByModule;
  /// Which of each unit's three compiles are needed, and those still to
  /// follow (unit, compile).
  std::vector<std::array<bool, 3>> Needed;
  std::vector<std::pair<size_t, size_t>> Todo;
  /// The modules imported for the native machine, in the order of first
  /// requirement, by the name native-machine compiles require; the compile
  /// (unit, compile) that first required each, and its command's start.
  std::vector<PlannedImport> Imports;
  llvm::StringMap<size_t> ImportIndex;
  std::vector<std::pair<size_t, size_t>> ImportFrom;
  std::vector<std::vector<std::string>> ImportBase;

  /// The three compiles of each unit, and the module file of each module a
  /// needed compile provides, by providedKey.
  std::vector<PlannedCompile> Plan;
  llvm::StringMap<std::string> ModuleFileOf;
  /// By module: the module file of the first target that compiles it.
  llvm::StringMap<std::string> ModuleFileOfAny;

  std::vector<std::string> LibFile, LibLinkInput, CopyFile, CopyLinkInput;
  std::vector<std::vector<std::string>> LibObjects, CopyObjects;

  /// The unit that provides each module a needed native-machine compile
  /// provides; which units have a step library, and its files.
  /// The unit of each target that provides each module, by providedKey: two
  /// targets may each compile the same module source.
  llvm::StringMap<size_t> ProvidedBy;
  static std::string providedKey(size_t Target, StringRef Module) {
    return std::to_string(Target) + ":" + Module.str();
  }
  std::vector<signed char> HasNativeMemo;
  std::vector<bool> HasStep;
  std::vector<std::string> StepFile, StepLinkInput;

  std::vector<PlannedLink> Links;
};
} // namespace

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
  return PlanBuilder(Tool, gcpp::planFile(DirArg, CWD), Errs)
      .run(Commands, DatabasePath, TargetsPath, CWD);
}
