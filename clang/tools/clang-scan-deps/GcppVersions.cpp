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
//   native   program          m@native-for-program
//
// rewriteRule renames the P1689 rule of one compile so, and applies the plan
// (-fgcpp-plan=): a compile the plan does not need provides its name and
// requires nothing. writePlan is the plan step (-format=gcpp-plan): from a
// compilation database of the program's ordinary compiles it works out which
// of the four compiles of each unit are needed and writes plan.json, one
// entry file per compile, a dependency file, and cleans the native module
// directory.
//
//===----------------------------------------------------------------------===//

#include "GcppVersions.h"
#include "clang/Basic/GcppPlan.h"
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
#include <array>
#include <set>
#include <tuple>

using namespace clang;
using namespace clang::tooling;
using namespace clang::dependencies;

namespace {

enum Version { TargetVersion = 0, NativeVersion = 1 };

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

bool startsWithOption(StringRef A, StringRef Opt) { return A.starts_with(Opt); }

/// Whether \p A is a build system's module map of a compile (CMake's
/// `@<object>.modmap`): written per compile, after the plan.
bool isModuleMap(StringRef A) {
  return A.starts_with("@") && A.ends_with(".modmap");
}

/// The command line of a scan of one version: no dependency file and no
/// module map of the build; the native version with -fgcpp-native-build.
std::vector<std::string> scanCommandLine(const std::vector<std::string> &In,
                                         Version Ver, StringRef DepsTarget) {
  std::vector<std::string> Out;
  for (size_t I = 0; I < In.size(); ++I) {
    StringRef A = In[I];
    if (A == "-MD" || A == "-MMD" || isModuleMap(A))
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
  /// The files the scans read (from the cache too).
  const std::set<std::string> &deps() const { return Deps; }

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
      S.Imports.push_back({M.ModuleName, M.NativeImport});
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
  std::set<std::string> Deps;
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

/// The version and machine of a compile command (spec 4.6).
void versionOf(const std::vector<std::string> &Args, bool &NativeVersion,
               bool &NativeMachine) {
  NativeVersion = optionValue(Args, "-fmodule-version=") == StringRef("native");
  NativeMachine = hasOption(Args, "-fnative-machine");
}

/// The logical name an import of \p Name requires in a compile of version
/// \p NV for machine \p NM, from a unit of module \p Own.
std::string requiredName(StringRef Name, bool NativeImport, StringRef Own,
                         bool NV, bool NM) {
  if (gcpp::isStdModule(Name))
    return Name.str();
  StringRef Base = Name.split(':').first;
  // A partition of the importer's own module is of the importer's version.
  bool IV = Name.contains(':') && Base == Own.split(':').first ? NV
                                                              : NativeImport;
  return (Name + gcpp::nameSuffix(IV, NM)).str();
}

std::string quoted(StringRef S) {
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
  std::string Tmp =
      (Path + ".tmp" + Twine(llvm::sys::Process::getProcessId())).str();
  {
    std::error_code EC;
    llvm::raw_fd_ostream OS(Tmp, EC, llvm::sys::fs::OF_None);
    if (EC) {
      Errs << "cannot write '" << Tmp << "': " << EC.message() << "\n";
      return false;
    }
    OS << Text;
  }
  if (std::error_code EC = llvm::sys::fs::rename(Tmp, Path)) {
    Errs << "cannot write '" << Path << "': " << EC.message() << "\n";
    return false;
  }
  return true;
}

/// One of the four compiles of a unit, in the plan's order.
struct Variant {
  bool NV, NM;
  StringRef Suffix; // of the object and module file
};
const Variant Variants[4] = {{false, false, ""},
                             {true, true, "n"},
                             {false, true, "fn"},
                             {true, false, "nt"}};

/// The command of a compile: the entry's, with the version flags after the
/// compiler and the outputs renamed.
std::vector<std::string> variantCommand(const CompileCommand &C,
                                        const Variant &V, bool Interface) {
  if (V.Suffix.empty())
    return C.CommandLine;
  std::vector<std::string> Out;
  std::string Object;
  for (size_t I = 0; I < C.CommandLine.size(); ++I) {
    StringRef A = C.CommandLine[I];
    if (I == 0) {
      Out.push_back(A.str());
      if (V.NV)
        Out.push_back("-fmodule-version=native");
      if (V.NM)
        Out.push_back("-fnative-machine");
      continue;
    }
    if (A.starts_with("-fmodule-output") || isModuleMap(A))
      continue;
    if (A == "-o" && I + 1 < C.CommandLine.size()) {
      Object = C.CommandLine[++I];
      continue;
    }
    if (A.starts_with("-o") && A.size() > 2) {
      Object = A.substr(2).str();
      continue;
    }
    Out.push_back(A.str());
  }
  if (Object.empty())
    return Out;
  StringRef Ext = llvm::sys::path::extension(Object);
  StringRef Stem = StringRef(Object).drop_back(Ext.size());
  Out.push_back("-o");
  Out.push_back((Stem + "." + V.Suffix + Ext).str());
  if (Interface)
    Out.push_back(("-fmodule-output=" + Stem + "." + V.Suffix + ".pcm").str());
  return Out;
}

/// A compile of the plan.
struct PlannedCompile {
  std::string File;
  const Variant *V;
  bool Needed = false;
  std::optional<std::string> Provides;
  std::vector<std::string> Requires;
  std::vector<std::string> Command;
};

/// The JSON of one compile, indented by \p Indent spaces.
std::string compileJSON(const PlannedCompile &P, unsigned Indent) {
  std::string In(Indent, ' ');
  std::string Out = In + "{\n";
  auto Key = [&](StringRef K, const std::string &V, bool Last = false) {
    Out += In + "  " + quoted(K) + ": " + V + (Last ? "\n" : ",\n");
  };
  auto Array = [](const std::vector<std::string> &Items) {
    std::string S = "[";
    for (size_t I = 0; I != Items.size(); ++I)
      S += (I ? ", " : "") + quoted(Items[I]);
    return S + "]";
  };
  Key("file", quoted(P.File));
  Key("module-version", quoted(P.V->NV ? "native" : "target"));
  Key("machine", quoted(P.V->NM ? "native" : "program"));
  Key("needed", P.Needed ? "true" : "false");
  if (P.Provides)
    Key("provides", quoted(*P.Provides));
  if (P.Needed)
    Key("requires", Array(P.Requires));
  Key("command", Array(P.Command), /*Last=*/true);
  return Out + In + "}";
}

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

} // namespace

bool gcpp::rewriteRule(const CompileCommand &Command, StringRef CWD,
                       P1689Rule &Rule, std::string &PlanEntry,
                       llvm::raw_ostream &Errs) {
  const std::vector<std::string> &Args = Command.CommandLine;
  bool NV, NM;
  versionOf(Args, NV, NM);
  if (std::optional<StringRef> PlanDir = optionValue(Args, "-fgcpp-plan=")) {
    std::string File = gcpp::planFile(Command.Filename, CWD);
    SmallString<256> Entry(*PlanDir);
    if (llvm::sys::path::is_relative(Entry)) {
      Entry = CWD;
      llvm::sys::path::append(Entry, *PlanDir);
    }
    llvm::sys::path::append(Entry, gcpp::planKey(File, NV, NM) + ".json");
    PlanEntry = std::string(Entry);
    auto Buf = llvm::MemoryBuffer::getFile(Entry);
    if (!Buf) {
      Errs << "no entry for this compile in the plan: '" << Entry << "' ("
           << File << ")\n";
      return false;
    }
    llvm::Expected<llvm::json::Value> V = llvm::json::parse((*Buf)->getBuffer());
    const llvm::json::Object *O = V ? V->getAsObject() : nullptr;
    if (!O) {
      if (!V)
        llvm::consumeError(V.takeError());
      Errs << "the plan entry '" << Entry << "' is not valid\n";
      return false;
    }
    // An empty compile requires nothing; it provides its unit's name (its
    // scan names the module of a unit outside the build).
    if (!O->getBoolean("needed").value_or(true))
      Rule.Requires.erase(
          llvm::remove_if(Rule.Requires,
                          [](const P1689ModuleInfo &M) {
                            return !M.ImplementationOf;
                          }),
          Rule.Requires.end());
  }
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
    M.ModuleName = requiredName(M.ModuleName, M.NativeImport, Own, NV, NM);
  }
  return true;
}

bool gcpp::writePlan(DependencyScanningTool &Tool, StringRef DatabasePath,
                     StringRef OutputPath, StringRef PlanDir,
                     StringRef DepFile, StringRef NativeModuleDir,
                     llvm::raw_ostream &Errs) {
  if (OutputPath.empty() || OutputPath == "-" || PlanDir.empty()) {
    Errs << "-format=gcpp-plan needs -o <plan.json> and -gcpp-plan-dir=<dir>\n";
    return false;
  }
  std::string Err;
  std::unique_ptr<JSONCompilationDatabase> DB =
      JSONCompilationDatabase::loadFromFile(DatabasePath, Err,
                                            JSONCommandLineSyntax::AutoDetect);
  if (!DB) {
    Errs << Err << "\n";
    return false;
  }
  std::vector<CompileCommand> Cmds;
  for (const CompileCommand &C : DB->getAllCompileCommands())
    if (!optionValue(C.CommandLine, "-fmodule-version=") &&
        !hasOption(C.CommandLine, "-fnative-machine"))
      Cmds.push_back(C);

  SmallString<256> CacheDir(PlanDir);
  llvm::sys::path::append(CacheDir, "scan-cache");
  Scanner S(Tool, CacheDir, Errs);
  std::vector<Unit> Units(Cmds.size());
  for (size_t I = 0; I != Cmds.size(); ++I)
    if (!S.scan(Cmds[I], Cmds[I].Directory, Units[I]))
      return false;

  // Which compiles are needed: from the roots (every unit's first compile,
  // the second compile of every unit with a native version), following what
  // each needed compile imports, compiled for its machine.
  llvm::StringMap<std::vector<size_t>> ByModule;
  for (size_t I = 0; I != Units.size(); ++I)
    if (Units[I].K != Unit::None)
      ByModule[Units[I].Base].push_back(I);
  auto VariantOf = [](bool NV, bool NM) -> size_t {
    for (size_t V = 0; V != 4; ++V)
      if (Variants[V].NV == NV && Variants[V].NM == NM)
        return V;
    return 0;
  };
  std::vector<std::array<bool, 4>> Needed(Units.size(), {false, false, false,
                                                         false});
  std::vector<std::pair<size_t, size_t>> Todo;
  std::set<std::tuple<std::string, bool, bool>> Marked;
  auto Mark = [&](StringRef Base, bool NV, bool NM) {
    if (!Marked.insert({Base.str(), NV, NM}).second)
      return;
    auto It = ByModule.find(Base);
    if (It == ByModule.end())
      return; // external: listed, not followed
    for (size_t U : It->second)
      if (Units[U].has(NV ? NativeVersion : TargetVersion))
        Todo.push_back({U, VariantOf(NV, NM)});
  };
  for (size_t I = 0; I != Units.size(); ++I) {
    Todo.push_back({I, 0});
    if (Units[I].has(NativeVersion))
      Todo.push_back({I, 1});
  }
  while (!Todo.empty()) {
    auto [U, V] = Todo.back();
    Todo.pop_back();
    if (Needed[U][V])
      continue;
    Needed[U][V] = true;
    const Variant &Var = Variants[V];
    const Unit &Un = Units[U];
    if (Un.K == Unit::Implementation)
      Mark(Un.Base, Var.NV, Var.NM);
    for (const Import &Imp : Un.V[Var.NV ? NativeVersion : TargetVersion].Imports) {
      if (gcpp::isStdModule(Imp.Name))
        continue;
      StringRef Base = StringRef(Imp.Name).split(':').first;
      bool IV = StringRef(Imp.Name).contains(':') && Base == Un.Base
                    ? Var.NV
                    : Imp.Native;
      Mark(Base, IV, Var.NM);
    }
  }

  std::vector<PlannedCompile> Plan;
  for (size_t I = 0; I != Cmds.size(); ++I) {
    const Unit &Un = Units[I];
    bool Interface = Un.K == Unit::Interface || Un.K == Unit::Partition;
    for (size_t V = 0; V != 4; ++V) {
      const Variant &Var = Variants[V];
      PlannedCompile P;
      P.File = gcpp::planFile(Cmds[I].Filename, Cmds[I].Directory);
      P.V = &Var;
      P.Needed = Needed[I][V];
      if (Interface && P.Needed)
        P.Provides = Un.Module + gcpp::nameSuffix(Var.NV, Var.NM).str();
      if (P.Needed) {
        llvm::StringSet<> Seen;
        auto Add = [&](std::string N) {
          if (Seen.insert(N).second)
            P.Requires.push_back(std::move(N));
        };
        if (Un.K == Unit::Implementation)
          Add(Un.Base + gcpp::nameSuffix(Var.NV, Var.NM).str());
        for (const Import &Imp :
             Un.V[Var.NV ? NativeVersion : TargetVersion].Imports)
          Add(requiredName(Imp.Name, Imp.Native, Un.Module, Var.NV, Var.NM));
      }
      P.Command = variantCommand(Cmds[I], Var, Interface);
      Plan.push_back(std::move(P));
    }
  }

  // plan.json and one file per compile, each written only when it changed.
  std::string Text = "{\n  \"version\": 1,\n  \"compiles\": [\n";
  for (size_t I = 0; I != Plan.size(); ++I)
    Text += compileJSON(Plan[I], 4) + (I + 1 != Plan.size() ? ",\n" : "\n");
  Text += "  ]\n}\n";
  bool OK = true;
  for (const PlannedCompile &P : Plan) {
    SmallString<256> Entry(PlanDir);
    llvm::sys::path::append(Entry,
                            gcpp::planKey(P.File, P.V->NV, P.V->NM) + ".json");
    OK &= writeIfChanged(Entry, compileJSON(P, 0) + "\n", Errs);
  }
  OK &= writeIfChanged(OutputPath, Text, Errs);

  if (!DepFile.empty()) {
    std::set<std::string> Deps = S.deps();
    Deps.insert(gcpp::planFile(DatabasePath, "."));
    std::string D = makeEscape(OutputPath) + ":";
    for (const std::string &F : Deps)
      D += " \\\n  " + makeEscape(F);
    OK &= writeIfChanged(DepFile, D + "\n", Errs);
  }

  // No stale native module files: only those of needed compiles stay.
  if (!NativeModuleDir.empty()) {
    llvm::StringSet<> Keep;
    for (const PlannedCompile &P : Plan)
      if (P.Needed && P.V->NV && P.V->NM && P.Provides)
        Keep.insert(gcpp::nativeModuleFileName(*P.Provides));
    std::error_code EC;
    for (llvm::sys::fs::directory_iterator It(NativeModuleDir, EC), End;
         !EC && It != End; It.increment(EC)) {
      StringRef Name = llvm::sys::path::filename(It->path());
      if (Name.ends_with(".pcm") && !Keep.contains(Name))
        llvm::sys::fs::remove(It->path());
    }
  }
  return OK;
}
