//===--- SemaNativeModules.cpp - Modules of the program built natively ----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// `native import m;` (recon/spec/behavior.md 4.5): the compiler builds the
/// native version of the program's module m itself, with the modules it
/// imports, from the module sources of the program (-fnative-module-sources=,
/// a file listing them, written by the gcpp CMake package). Each unit says in
/// its first lines which versions it is part of; the units of the native
/// version are compiled natively (NativeBuildCache: objects and module files
/// in the cache, shared by concurrent compilers), linked into one library
/// loaded with the native libraries given, and the module file of m is what
/// the import loads.
///
//===----------------------------------------------------------------------===//

#include "clang/Basic/CharInfo.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Lex/PreprocessorOptions.h"
#include "clang/Sema/NativeBuildCache.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaNative.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/IOSandbox.h"
#include <map>
#include <set>

using namespace clang;

/// The cc1 option of a build of the native version of a unit (the front end
/// compiles the units of that version, and `__GCPP_NATIVE__` is defined).
static constexpr const char *NativeBuildOption = "-fgcpp-native-build";

namespace {
/// The words of the first statements of a source, comments and
/// preprocessing directives left out: identifiers, and each punctuator as a
/// word of its own.
class StatementReader {
  StringRef Text;
  size_t Pos = 0;
  bool AtLineStart = true;

  void skipSpaceAndComments() {
    while (Pos < Text.size()) {
      char C = Text[Pos];
      if (C == '\n') {
        AtLineStart = true;
        ++Pos;
      } else if (isWhitespace(C)) {
        ++Pos;
      } else if (Text.substr(Pos).starts_with("//")) {
        Pos = Text.find('\n', Pos);
        if (Pos == StringRef::npos)
          Pos = Text.size();
      } else if (Text.substr(Pos).starts_with("/*")) {
        size_t E = Text.find("*/", Pos + 2);
        Pos = E == StringRef::npos ? Text.size() : E + 2;
      } else if (C == '#' && AtLineStart) {
        // A directive, with its continuation lines.
        while (Pos < Text.size() && Text[Pos] != '\n') {
          if (Text[Pos] == '\\' && Pos + 1 < Text.size() &&
              Text[Pos + 1] == '\n')
            ++Pos;
          ++Pos;
        }
      } else {
        return;
      }
    }
  }

public:
  explicit StatementReader(StringRef Text) : Text(Text) {}

  /// The words up to the next ';' (without it); false at the end, or at a
  /// statement too long to be a module or import declaration.
  bool next(SmallVectorImpl<StringRef> &Words) {
    Words.clear();
    while (true) {
      skipSpaceAndComments();
      if (Pos >= Text.size())
        return false;
      AtLineStart = false;
      char C = Text[Pos];
      if (C == ';') {
        ++Pos;
        return true;
      }
      size_t B = Pos;
      if (isAsciiIdentifierStart(C)) {
        while (Pos < Text.size() && isAsciiIdentifierContinue(Text[Pos]))
          ++Pos;
      } else if (C == '<' || C == '"') {
        // A header name: one word.
        char End = C == '<' ? '>' : '"';
        size_t E = Text.find(End, Pos + 1);
        Pos = E == StringRef::npos ? Text.size() : E + 1;
      } else {
        ++Pos;
      }
      Words.push_back(Text.slice(B, Pos));
      if (Words.size() > 64)
        return false;
    }
  }
};

/// "a.b:c" from the words from \p I on (stops at anything else).
std::string moduleName(ArrayRef<StringRef> Words, size_t I) {
  std::string N;
  for (; I < Words.size(); ++I) {
    StringRef W = Words[I];
    if (W == "." || W == ":" || isAsciiIdentifierStart(W[0]))
      N += W.str();
    else
      break;
  }
  return N;
}
} // namespace

bool SemaNative::scanModuleSources(SourceLocation Loc) {
  if (Units)
    return true;
  Units.emplace();
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  const PreprocessorOptions &PPOpts = S.getPreprocessor().getPreprocessorOpts();
  std::vector<std::string> Paths;
  for (const std::string &List : PPOpts.NativeModuleSources) {
    auto Buf = llvm::MemoryBuffer::getFile(absolutePath(List), /*IsText=*/true);
    if (!Buf) {
      S.Diag(Loc, diag::err_native_module_sources)
          << List << Buf.getError().message();
      return false;
    }
    SmallVector<StringRef, 32> Lines;
    (*Buf)->getBuffer().split(Lines, '\n', -1, /*KeepEmpty=*/false);
    for (StringRef L : Lines) {
      L = L.trim();
      if (!L.empty() && !llvm::is_contained(Paths, absolutePath(L)))
        Paths.push_back(absolutePath(L));
    }
  }
  for (const std::string &P : Paths) {
    auto Buf = llvm::MemoryBuffer::getFile(P, /*IsText=*/true);
    if (!Buf) {
      S.Diag(Loc, diag::err_native_source_read)
          << P << Buf.getError().message();
      return false;
    }
    StatementReader R((*Buf)->getBuffer());
    ModuleUnit U;
    U.Path = P;
    SmallVector<StringRef, 16> W;
    while (R.next(W)) {
      size_t I = 0;
      bool Export = I < W.size() && W[I] == "export";
      if (Export)
        ++I;
      bool Native = false, Target = false;
      while (I < W.size() && (W[I] == "native" || W[I] == "target")) {
        (W[I] == "native" ? Native : Target) = true;
        ++I;
      }
      if (I < W.size() && W[I] == "module") {
        if (I + 1 == W.size())
          continue; // module; (the global module fragment)
        if (W[I + 1] == ":")
          break; // module :private;
        U.Module = moduleName(W, I + 1);
        U.Interface = Export || StringRef(U.Module).contains(':');
        U.Native = Native;
        U.Target = Target || !Native;
        continue;
      }
      if (I < W.size() && W[I] == "import" && !U.Module.empty()) {
        std::string M = moduleName(W, I + 1);
        if (!M.empty())
          U.Imports.emplace_back(M, Native);
        continue;
      }
      if (!U.Module.empty() || I != 0 || Export)
        break; // the first declaration of the purview
    }
    if (!U.Module.empty())
      Units->push_back(std::move(U));
  }
  return true;
}

std::string SemaNative::nativeModuleFile(StringRef Name, SourceLocation Loc) {
  auto Known = NativeModuleFileOf.find(Name);
  if (Known != NativeModuleFileOf.end())
    return Known->getValue();
  if (!scanModuleSources(Loc))
    return "";
  // The builds read and write the cache and run the native compiler.
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  const PreprocessorOptions &PPOpts = S.getPreprocessor().getPreprocessorOpts();

  // The interface unit of each version of each module and partition.
  // Key: (module, native).
  using Node = std::pair<std::string, bool>;
  std::map<Node, const ModuleUnit *> Interfaces;
  for (const ModuleUnit &U : *Units)
    if (U.Interface)
      for (bool N : {false, true})
        if (N ? U.Native : U.Target)
          Interfaces.emplace(Node(U.Module, N), &U);

  if (!Interfaces.count(Node(Name.str(), true))) {
    if (Interfaces.count(Node(Name.str(), false))) {
      S.Diag(Loc, diag::err_native_import_version) << Name;
    } else {
      // A module of a native library given is not imported (4.5).
      int Why = PPOpts.NativeModuleSources.empty() ? 2 : 0;
      if (llvm::is_contained(PPOpts.NativeModuleNames, Name))
        Why = 1;
      S.Diag(Loc, diag::err_native_import_no_module) << Name << Why;
    }
    return "";
  }

  if (!ModuleCache) {
    NativeBuildCache::Settings Set;
    if (!nativeSettings(Loc, Set))
      return "";
    llvm::append_range(Set.PassThrough, PPOpts.NativePreprocessorArgs);
    // The native libraries given are ordinary dependencies of native code.
    for (size_t I = 0; I != PPOpts.NativeModuleFiles.size(); ++I)
      if (I < PPOpts.NativeModuleNames.size() &&
          !PPOpts.NativeModuleNames[I].empty())
        Set.PassThrough.push_back("-fmodule-file=" +
                                  PPOpts.NativeModuleNames[I] + "=" +
                                  absolutePath(PPOpts.NativeModuleFiles[I]));
    ModuleCache = std::make_unique<NativeBuildCache>(S.getDiagnostics(), Set);
  }

  // The interfaces the native version of Name needs, in the order they are
  // built: each after what it imports. An import of a module that is not
  // the program's (std, a library of the native project) is an ordinary
  // dependency, found by the options.
  auto Resolve = [&](const ModuleUnit &U, const std::string &Imported,
                     bool NativeImport, bool InNative) -> std::optional<Node> {
    std::string M = Imported;
    if (StringRef(M).starts_with(":"))
      return Node(StringRef(U.Module).split(':').first.str() + M, InNative);
    Node N(M, NativeImport);
    if (Interfaces.count(N))
      return N;
    return std::nullopt;
  };
  std::vector<Node> Order;
  std::set<Node> Visiting, Done;
  std::map<Node, std::set<Node>> Deps;
  std::function<void(const Node &)> Visit = [&](const Node &N) {
    if (Done.count(N) || !Visiting.insert(N).second)
      return;
    auto It = Interfaces.find(N);
    if (It != Interfaces.end()) {
      std::set<Node> &D = Deps[N];
      for (const auto &[Imported, NativeImport] : It->second->Imports)
        if (auto Dep = Resolve(*It->second, Imported, NativeImport, N.second)) {
          Visit(*Dep);
          D.insert(*Dep);
          D.insert(Deps[*Dep].begin(), Deps[*Dep].end());
        }
    }
    // What the implementation units of the module import is built first too
    // (not a dependency of the interface).
    if (!StringRef(N.first).contains(':'))
      for (const ModuleUnit &U : *Units)
        if (!U.Interface && U.Module == N.first &&
            (N.second ? U.Native : U.Target))
          for (const auto &[Imported, NativeImport] : U.Imports)
            if (auto Dep = Resolve(U, Imported, NativeImport, N.second))
              Visit(*Dep);
    Visiting.erase(N);
    Done.insert(N);
    Order.push_back(N);
  };
  Visit(Node(Name.str(), true));

  auto Quote = [](StringRef S) { return "'" + S.str() + "'"; };
  std::map<Node, std::string> Files;
  for (const auto &E : NativeModuleFileOf)
    Files[Node(E.getKey().str(), true)] = E.getValue();
  auto OptionsFor = [&](bool InNative, const std::set<Node> &D) {
    std::string O;
    if (InNative)
      O += std::string("-Xclang ") + NativeBuildOption + " ";
    for (const Node &Dep : D)
      O += Quote("-fmodule-file=" + Dep.first + "=" + Files[Dep]) + " ";
    return O;
  };
  auto Build = [&](const ModuleUnit &U, bool InNative,
                   const std::set<Node> &D, NativeBuildCache::Object &Out) {
    NativeBuildCache::Source Src{U.Path};
    Src.ModuleInterface = U.Interface;
    Src.Language = U.Interface ? "c++-module" : "c++";
    std::vector<NativeBuildCache::Object> Objs;
    if (!ModuleCache->buildObjects(Loc, Src, OptionsFor(InNative, D), Objs) ||
        Objs.empty() || Objs[0].Key.empty())
      return false;
    Out = Objs[0];
    return true;
  };

  std::vector<NativeBuildCache::Object> Objects;
  for (const Node &N : Order) {
    auto It = Interfaces.find(N);
    if (It == Interfaces.end() || Files.count(N))
      continue;
    NativeBuildCache::Object O;
    if (!Build(*It->second, N.second, Deps[N], O))
      return "";
    if (O.ModuleFile.empty()) {
      S.Diag(Loc, diag::err_native_source_compile) << It->second->Path;
      return "";
    }
    Files[N] = O.ModuleFile;
    Objects.push_back(O);
    BuiltModules.push_back({N.first, O.ModuleFile, N.second});
    if (N.second)
      NativeModuleFileOf[N.first] = O.ModuleFile;
  }
  // The implementation units of the modules built, in their version.
  for (const Node &N : Order) {
    if (StringRef(N.first).contains(':'))
      continue;
    for (const ModuleUnit &U : *Units) {
      if (U.Interface || U.Module != N.first ||
          !(N.second ? U.Native : U.Target))
        continue;
      std::set<Node> D = Deps[N];
      D.insert(N);
      for (const auto &[Imported, NativeImport] : U.Imports)
        if (auto Dep = Resolve(U, Imported, NativeImport, N.second)) {
          D.insert(*Dep);
          D.insert(Deps[*Dep].begin(), Deps[*Dep].end());
        }
      NativeBuildCache::Object O;
      if (!Build(U, N.second, D, O))
        return "";
      Objects.push_back(O);
    }
  }

  // One library of everything built natively in this compilation.
  for (NativeBuildCache::Object &O : Objects)
    if (!llvm::any_of(BuiltObjects, [&](const NativeBuildCache::Object &B) {
          return B.Key == O.Key;
        }))
      BuiltObjects.push_back(O);
  std::string LinkOptions;
  for (const std::string &L : S.getLangOpts().NativeMacroLibs) {
    std::string O = ModuleCache->linkOptionsFor(Loc, absolutePath(L));
    if (O.empty())
      return "";
    LinkOptions += O;
  }
  std::string Lib = ModuleCache->buildLibrary(Loc, BuiltObjects, LinkOptions);
  if (Lib.empty())
    return "";
  BuiltLibs.assign(1, Lib);
  // Native code already loaded is loaded again, with this library, at the
  // next native call.
  if (Libs != LibState::NotLoaded || Cache) {
    release();
    Libs = LibState::NotLoaded;
    Cache.reset();
  }
  return NativeModuleFileOf[Name];
}
