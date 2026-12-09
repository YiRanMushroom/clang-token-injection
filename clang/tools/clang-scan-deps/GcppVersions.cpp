//===- GcppVersions.cpp - The versions of gcpp modules in P1689 -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// recon/spec/behavior.md 4.5, "Building". A module of the program may have a
// target version and a native version; each is compiled for the target its
// importer is compiled for. So a unit has up to four compilations:
//
//   version  compiled for     logical name           built by
//   target   program target   m                      the target's build
//   native   native target    m@native               the native build (twin)
//   native   program target   m@native.for-target    the target's build
//   target   native target    m@target.for-native    the native build (twin)
//
// The gcpp CMake package makes each target's native build a target of its
// own (<target>.gcpp-native, -fgcpp-native-twin), so each compile here is
// either for the program's target or for the native target. A unit is
// compiled in the versions someone needs: the target version for the
// program's target always (as any unit), the others when imported. An
// implementation unit has no module file; a version of it other than the
// ordinary one is named <module><suffix>.impl in <object>.gcpp-provides
// only: CMake takes a unit that provides a module for an interface (it must
// be in a CXX_MODULES file set), so the build system is not told.
//
// The other way round, CMake requires each unit of a CXX_MODULES file set to
// provide a module. In the native build, an interface unit of which no
// version is needed (a target-only module of a library) provides
// <module>@none.for-native, which nothing imports: the driver compiles the
// unit empty and writes an empty file for it.
//
//===----------------------------------------------------------------------===//

#include "GcppVersions.h"
#include "clang/Basic/DiagnosticOptions.h"
#include "clang/Frontend/TextDiagnosticPrinter.h"
#include "clang/Tooling/JSONCompilationDatabase.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/JSON.h"
#include "llvm/Support/MD5.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/raw_ostream.h"
#include <set>
#include <tuple>

using namespace clang;
using namespace clang::tooling;
using namespace clang::dependencies;

namespace {

enum Version { TargetVersion = 0, NativeVersion = 1 };
/// What a compile is for: the program's target or the native target.
enum For { ForProgram = 0, ForNative = 1 };

struct Import {
  std::string Name;
  bool Native = false;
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

  bool has(Version Ver) const {
    return K == None ? Ver == TargetVersion : V[Ver].InBuild;
  }
};

StringRef suffix(Version Ver, For F) {
  if (Ver == TargetVersion)
    return F == ForProgram ? "" : "@target.for-native";
  return F == ForNative ? "@native" : "@native.for-target";
}

bool startsWithOption(StringRef A, StringRef Opt) { return A.starts_with(Opt); }

/// The command line of a scan of one version: no dependency file and no
/// module map of the build; the native version with -fgcpp-native-build.
std::vector<std::string> scanCommandLine(const std::vector<std::string> &In,
                                         Version Ver, StringRef DepsTarget) {
  std::vector<std::string> Out;
  for (size_t I = 0; I < In.size(); ++I) {
    StringRef A = In[I];
    if (A == "-MD" || A == "-MMD" || startsWithOption(A, "-fgcpp-module-map="))
      continue;
    if (A == "-MF" || A == "-MT" || A == "-MQ") {
      ++I;
      continue;
    }
    if (startsWithOption(A, "-MF") || startsWithOption(A, "-MT") ||
        startsWithOption(A, "-MQ"))
      continue;
    Out.push_back(In[I]);
    if (I == 0 && Ver == NativeVersion) {
      Out.push_back("-Xclang");
      Out.push_back("-fgcpp-native-build");
    }
  }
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

  /// Scans both versions of the unit of \p Cmd.
  bool scan(const CompileCommand &Cmd, StringRef CWD, Unit &U) {
    U.Source = Cmd.Filename;
    for (Version Ver : {TargetVersion, NativeVersion})
      if (!scanVersion(Cmd, CWD, Ver, U))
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
      llvm::MD5 H;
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
    if (R->Provides) {
      U.Module = R->Provides->ModuleName;
      U.K = StringRef(U.Module).contains(':') ? Unit::Partition
                                               : Unit::Interface;
      S.InBuild = true;
    }
    for (const P1689ModuleInfo &M : R->Requires) {
      if (M.ImplementationOf) {
        U.Module = M.ModuleName;
        U.K = Unit::Implementation;
        S.InBuild = true;
        continue;
      }
      S.Imports.push_back({M.ModuleName, M.NativeImport});
    }
    U.Base = StringRef(U.Module).split(':').first.str();
    if (!CacheDir.empty())
      writeCache(CacheFile, Ver, U, parseMakeDeps(MakeOut));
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
    if (const llvm::json::Array *Deps = O->getArray("deps"))
      for (const llvm::json::Value &D : *Deps) {
        const llvm::json::Array *P = D.getAsArray();
        if (!P || P->size() != 2)
          return false;
        auto Path = (*P)[0].getAsString(), Time = (*P)[1].getAsString();
        if (!Path || !Time || modTime(*Path) != *Time)
          return false;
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
        const llvm::json::Array *P = I.getAsArray();
        if (!P || P->size() != 2)
          return false;
        S.Imports.push_back({(*P)[0].getAsString().value_or("").str(),
                             (*P)[1].getAsBoolean().value_or(false)});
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
      ImportsA.push_back(llvm::json::Array{I.Name, I.Native});
    llvm::json::Object O{{"deps", std::move(DepsA)},
                         {"inbuild", S.InBuild},
                         {"module", S.InBuild ? U.Module : std::string()},
                         {"kind", S.InBuild ? static_cast<int64_t>(U.K) : 0},
                         {"imports", std::move(ImportsA)}};
    llvm::sys::fs::create_directories(llvm::sys::path::parent_path(File));
    std::string Tmp = (File + ".tmp" + std::to_string(llvm::sys::Process::getProcessId())).str();
    {
      std::error_code EC;
      llvm::raw_fd_ostream OS(Tmp, EC);
      if (EC)
        return;
      OS << llvm::json::Value(std::move(O));
    }
    llvm::sys::fs::rename(Tmp, File);
  }

  DependencyScanningTool &Tool;
  std::string CacheDir;
  llvm::raw_ostream &Errs;
};

std::optional<StringRef> optionValue(const std::vector<std::string> &Args,
                                     StringRef Opt) {
  std::optional<StringRef> V;
  for (const std::string &A : Args)
    if (StringRef(A).starts_with(Opt))
      V = StringRef(A).substr(Opt.size());
  return V;
}

bool hasOption(const std::vector<std::string> &Args, StringRef Opt) {
  return llvm::any_of(Args, [&](const std::string &A) { return A == Opt; });
}

/// The versions needed, from the units of the whole project: (primary
/// module, version, compiled for).
using Needed = std::set<std::tuple<std::string, Version, For>>;

class Planner {
public:
  Planner(std::vector<Unit> &Units) : Units(Units) {
    for (Unit &U : Units)
      if (U.K != Unit::None)
        ByModule[U.Base].push_back(&U);
  }

  Needed plan() {
    // Every unit with a target version is compiled for the program's target.
    for (Unit &U : Units)
      if (U.has(TargetVersion))
        visit(U, TargetVersion, ForProgram);
    return std::move(N);
  }

private:
  bool hasVersion(StringRef Base, Version Ver) {
    auto It = ByModule.find(Base);
    if (It == ByModule.end())
      return false;
    return llvm::any_of(It->second,
                        [&](const Unit *U) { return U->has(Ver); });
  }

  void need(StringRef Base, Version Ver, For F) {
    if (!N.insert({Base.str(), Ver, F}).second)
      return;
    auto It = ByModule.find(Base);
    if (It == ByModule.end())
      return;
    for (Unit *U : It->second)
      if (U->has(Ver))
        visit(*U, Ver, F);
  }

  void visit(Unit &U, Version Ver, For F) {
    if (U.K != Unit::None)
      N.insert({U.Base, Ver, F});
    for (const Import &I : U.V[Ver].Imports) {
      StringRef Name = I.Name;
      StringRef Base = Name.split(':').first;
      // A partition is of the importer's version.
      Version IV = Name.contains(':') && Base == U.Base
                       ? Ver
                       : (I.Native ? NativeVersion : TargetVersion);
      need(Base, IV, F);
      // The program importing the target version of a module with a
      // native version: the native version is built for the native
      // libraries.
      if (F == ForProgram && IV == TargetVersion &&
          hasVersion(Base, NativeVersion))
        need(Base, NativeVersion, ForNative);
    }
  }

  std::vector<Unit> &Units;
  llvm::StringMap<std::vector<Unit *>> ByModule;
  Needed N;
};

std::string pathName(StringRef Name) {
  std::string S = Name.str();
  for (char &C : S)
    if (C == ':')
      C = '-';
  return S;
}

} // namespace

bool gcpp::rewriteRuleForVersions(DependencyScanningTool &Tool,
                                  const CompileCommand &Command,
                                  StringRef CWD, P1689Rule &Rule,
                                  llvm::raw_ostream &Errs) {
  const std::vector<std::string> &Args = Command.CommandLine;
  std::optional<StringRef> BMIDir = optionValue(Args, "-fgcpp-bmi-dir=");
  if (!BMIDir)
    return true;
  For F = hasOption(Args, "-fgcpp-native-twin") ? ForNative : ForProgram;
  SmallString<256> CacheDir(*BMIDir);
  llvm::sys::path::append(CacheDir, "scan-cache");
  Scanner S(Tool, CacheDir, Errs);

  Unit Own;
  if (!S.scan(Command, CWD, Own))
    return false;

  // Which versions are needed: from every compile of the project, else
  // every version the unit has.
  std::optional<Needed> N;
  std::vector<Unit> Units;
  if (std::optional<StringRef> Sources =
          optionValue(Args, "-fgcpp-scan-sources=")) {
    std::string Err;
    std::unique_ptr<JSONCompilationDatabase> DB =
        JSONCompilationDatabase::loadFromFile(*Sources, Err,
                                              JSONCommandLineSyntax::AutoDetect);
    if (DB) {
      for (const CompileCommand &C : DB->getAllCompileCommands()) {
        if (!optionValue(C.CommandLine, "-fgcpp-scan-sources=") ||
            hasOption(C.CommandLine, "-fgcpp-native-twin"))
          continue;
        Unit U;
        if (!S.scan(C, C.Directory, U))
          return false;
        Units.push_back(std::move(U));
      }
      N = Planner(Units).plan();
    }
  }
  // Modules that are not the program's own have no versions: the standard
  // library modules (std and std.*, names reserved to it) and modules no unit
  // of the project provides (another project's, or a module CMake makes for
  // `import std`). Their units and imports keep their names.
  auto Unversioned = [&](StringRef Base) {
    if (Base == "std" || Base.starts_with("std."))
      return true;
    if (!N)
      return false;
    for (const Unit &U : Units)
      if (U.K != Unit::None && U.Base == Base)
        return false;
    return true;
  };
  if (Own.K != Unit::None && Unversioned(Own.Base))
    return true;

  auto IsNeeded = [&](Version Ver) {
    if (!Own.has(Ver))
      return false;
    if (Ver == TargetVersion && F == ForProgram)
      return true;
    if (Own.K == Unit::None)
      return false;
    return !N || N->count({Own.Base, Ver, F});
  };

  Rule.Provides.reset();
  Rule.Requires.clear();
  Rule.VersionProvides.clear();
  llvm::StringSet<> Required;
  std::vector<std::string> ProvidedNames;
  for (Version Ver : {TargetVersion, NativeVersion}) {
    if (!IsNeeded(Ver))
      continue;
    StringRef Suf = suffix(Ver, F);
    if (Own.K == Unit::Implementation)
      ProvidedNames.push_back(Own.Module + Suf.str() + ".impl");
    if (Own.K == Unit::Interface || Own.K == Unit::Partition) {
      P1689ModuleInfo P;
      P.ModuleName = Own.Module + Suf.str();
      SmallString<256> Path(*BMIDir);
      llvm::sys::path::append(Path, pathName(P.ModuleName) + ".pcm");
      P.CompiledModulePath = std::string(Path);
      P.SourcePath = Own.Source;
      P.IsStdCXXModuleInterface = Own.K == Unit::Interface;
      ProvidedNames.push_back(P.ModuleName);
      Rule.VersionProvides.push_back(std::move(P));
    }
    // What this version imports, compiled for the same target.
    if (Own.K == Unit::Implementation)
      Required.insert(Own.Base + Suf.str());
    for (const Import &I : Own.V[Ver].Imports) {
      StringRef Base = StringRef(I.Name).split(':').first;
      if (Unversioned(Base)) {
        Required.insert(I.Name);
        continue;
      }
      Version IV = StringRef(I.Name).contains(':') && Base == Own.Base
                       ? Ver
                       : (I.Native ? NativeVersion : TargetVersion);
      Required.insert(I.Name + suffix(IV, F).str());
    }
  }
  if (F == ForNative && Rule.VersionProvides.empty() &&
      (Own.K == Unit::Interface || Own.K == Unit::Partition)) {
    P1689ModuleInfo P;
    P.ModuleName = Own.Module + "@none.for-native";
    SmallString<256> Path(*BMIDir);
    llvm::sys::path::append(Path, pathName(P.ModuleName) + ".pcm");
    P.CompiledModulePath = std::string(Path);
    P.SourcePath = Own.Source;
    P.IsStdCXXModuleInterface = Own.K == Unit::Interface;
    ProvidedNames.push_back(P.ModuleName);
    Rule.VersionProvides.push_back(std::move(P));
  }
  for (const auto &R : Required) {
    P1689ModuleInfo M;
    M.ModuleName = R.getKey().str();
    Rule.Requires.push_back(std::move(M));
  }
  llvm::sort(Rule.Requires, [](const P1689ModuleInfo &A,
                               const P1689ModuleInfo &B) {
    return A.ModuleName < B.ModuleName;
  });

  // The native versions this compile may call into (4.3: a target version's
  // @native_consteval declarations are found in its native version): of
  // every module the unit reaches through target imports, compiled for the
  // program's target.
  std::vector<std::string> NativeFiles;
  if (F == ForProgram && N) {
    llvm::StringMap<std::vector<const Unit *>> ByModule;
    for (const Unit &U : Units)
      if (U.K != Unit::None)
        ByModule[U.Base].push_back(&U);
    llvm::StringSet<> Seen;
    std::vector<std::string> Todo;
    auto Reach = [&](const Unit &U, Version Ver) {
      for (const Import &I : U.V[Ver].Imports)
        if (!I.Native && Seen.insert(StringRef(I.Name).split(':').first).second)
          Todo.push_back(StringRef(I.Name).split(':').first.str());
    };
    Reach(Own, TargetVersion);
    while (!Todo.empty()) {
      std::string M = Todo.back();
      Todo.pop_back();
      auto It = ByModule.find(M);
      if (It == ByModule.end())
        continue;
      bool HasNative = false;
      for (const Unit *U : It->second) {
        HasNative |= U->has(NativeVersion);
        if (U->has(TargetVersion))
          Reach(*U, TargetVersion);
      }
      if (HasNative) {
        SmallString<256> Path(*BMIDir);
        llvm::sys::path::append(Path, pathName(M + "@native") + ".pcm");
        NativeFiles.push_back(std::string(Path));
      }
    }
    llvm::sort(NativeFiles);
  }

  // For the driver: which of the module map's modules this compile provides
  // (P <name>), and the native module files it loads (N <file>).
  if (!Rule.PrimaryOutput.empty()) {
    SmallString<256> Side(Rule.PrimaryOutput);
    if (llvm::sys::path::is_relative(Side)) {
      Side = CWD;
      llvm::sys::path::append(Side, Rule.PrimaryOutput);
    }
    Side += ".gcpp-provides";
    llvm::sys::fs::create_directories(llvm::sys::path::parent_path(Side));
    std::string Text;
    for (const std::string &P : ProvidedNames)
      Text += "P " + P + "\n";
    for (const std::string &F : NativeFiles)
      Text += "N " + F + "\n";
    std::string Old;
    if (auto B = llvm::MemoryBuffer::getFile(Side))
      Old = (*B)->getBuffer().str();
    if (Old != Text || !llvm::sys::fs::exists(Side)) {
      std::error_code EC;
      llvm::raw_fd_ostream OS(Side, EC);
      OS << Text;
    }
  }
  return true;
}
