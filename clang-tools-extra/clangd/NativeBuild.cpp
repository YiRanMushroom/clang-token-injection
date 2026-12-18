//===--- NativeBuild.cpp - Native code builds for a saved file -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "NativeBuild.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/JSON.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/Program.h"

namespace clang {
namespace clangd {
namespace {

namespace path = llvm::sys::path;

std::string normalized(llvm::StringRef P) {
  llvm::SmallString<256> S(P);
  path::remove_dots(S, /*remove_dot_dot=*/true);
  path::native(S);
#ifdef _WIN32
  return llvm::StringRef(S).lower();
#else
  return std::string(S);
#endif
}

/// The CMake build directory at or above \p Dir, and its Ninja.
std::optional<std::pair<std::string, std::string>>
cmakeBuild(llvm::StringRef Dir) {
  for (; !Dir.empty(); Dir = path::parent_path(Dir)) {
    llvm::SmallString<256> Cache(Dir);
    path::append(Cache, "CMakeCache.txt");
    auto Buf = llvm::MemoryBuffer::getFile(Cache);
    if (!Buf)
      continue;
    std::string Ninja;
    llvm::StringRef Text = (*Buf)->getBuffer();
    while (!Text.empty()) {
      auto [Line, Rest] = Text.split('\n');
      Text = Rest;
      Line = Line.rtrim("\r");
      if (Line.consume_front("CMAKE_MAKE_PROGRAM:")) {
        Ninja = Line.split('=').second.str();
        break;
      }
    }
    if (Ninja.empty())
      if (auto P = llvm::sys::findProgramByName("ninja"))
        Ninja = *P;
    return std::pair(Dir.str(), Ninja);
  }
  return std::nullopt;
}

/// The library of the first native compile of the plan of \p Cmd's build
/// directory that \p Wanted accepts.
std::optional<NativeBuild>
findNativeBuild(const tooling::CompileCommand &Cmd,
                llvm::function_ref<bool(const llvm::json::Object &)> Wanted);

} // namespace

std::optional<NativeBuild> nativeBuildFor(PathRef File,
                                          const tooling::CompileCommand &Cmd) {
  std::string Want = normalized(File);
  return findNativeBuild(Cmd, [&](const llvm::json::Object &C) {
    std::optional<llvm::StringRef> F = C.getString("file");
    return F && normalized(*F) == Want;
  });
}

std::optional<NativeBuild>
nativeBuildForModule(llvm::StringRef Module,
                     const tooling::CompileCommand &Cmd) {
  return findNativeBuild(Cmd, [&](const llvm::json::Object &C) {
    std::optional<llvm::StringRef> P = C.getString("provides");
    return P && P->split('@').first == Module;
  });
}

namespace {
std::optional<NativeBuild>
findNativeBuild(const tooling::CompileCommand &Cmd,
                llvm::function_ref<bool(const llvm::json::Object &)> Wanted) {
  auto Build = cmakeBuild(Cmd.Directory);
  if (!Build || Build->second.empty())
    return std::nullopt;
  llvm::SmallString<256> Dir(Build->first);
  path::append(Dir, "gcpp");
  llvm::SmallString<256> Plan(Dir);
  path::append(Plan, "plan.json");
  auto Buf = llvm::MemoryBuffer::getFile(Plan);
  if (!Buf)
    return std::nullopt;
  llvm::Expected<llvm::json::Value> V = llvm::json::parse((*Buf)->getBuffer());
  if (!V) {
    llvm::consumeError(V.takeError());
    return std::nullopt;
  }
  const llvm::json::Object *O = V->getAsObject();
  if (!O)
    return std::nullopt;
  const llvm::json::Array *Compiles = O->getArray("compiles");
  const llvm::json::Array *Links = O->getArray("links");
  if (!Compiles || !Links)
    return std::nullopt;
  for (const llvm::json::Value &C : *Compiles) {
    const llvm::json::Object *CO = C.getAsObject();
    if (!CO || CO->getString("machine") != "native" || !Wanted(*CO))
      continue;
    const llvm::json::Array *Outputs = CO->getArray("outputs");
    if (!Outputs)
      continue;
    for (const llvm::json::Value &L : *Links) {
      const llvm::json::Object *LO = L.getAsObject();
      const llvm::json::Array *Inputs = LO ? LO->getArray("inputs") : nullptr;
      const llvm::json::Array *LibOut = LO ? LO->getArray("outputs") : nullptr;
      if (!Inputs || !LibOut || LibOut->empty() || !LibOut->front().getAsString())
        continue;
      bool Uses = llvm::any_of(*Inputs, [&](const llvm::json::Value &In) {
        return llvm::any_of(*Outputs, [&](const llvm::json::Value &Out) {
          return In.getAsString() && Out.getAsString() &&
                 normalized(*In.getAsString()) == normalized(*Out.getAsString());
        });
      });
      if (!Uses)
        continue;
      NativeBuild B;
      B.Dir = std::string(Dir);
      B.Ninja = Build->second;
      B.Library = LibOut->front().getAsString()->str();
      if (std::optional<llvm::StringRef> P = CO->getString("provides"))
        B.Name = P->split('@').first.str();
      else
        B.Name = LO->getString("target").value_or("").str();
      return B;
    }
  }
  return std::nullopt;
}
} // namespace

std::string nativeBuildLock(llvm::StringRef Dir) {
  llvm::SmallString<256> P(Dir);
  path::append(P, "build.lock");
  return std::string(P);
}

llvm::Error runNativeBuild(const NativeBuild &B) {
  std::string Lock = nativeBuildLock(B.Dir);
  int FD;
  if (std::error_code EC = llvm::sys::fs::openFileForWrite(
          Lock, FD, llvm::sys::fs::CD_OpenAlways))
    return llvm::createStringError(EC, "cannot open '%s'", Lock.c_str());
  llvm::scope_exit Close([&] {
    llvm::sys::fs::unlockFile(FD);
    llvm::sys::Process::SafelyCloseFileDescriptor(FD);
  });
  if (std::error_code EC = llvm::sys::fs::lockFile(FD))
    return llvm::createStringError(EC, "cannot lock '%s'", Lock.c_str());
  llvm::SmallString<256> NinjaFile(B.Dir);
  path::append(NinjaFile, "native.ninja");
  llvm::SmallString<256> Log;
  if (std::error_code EC =
          llvm::sys::fs::createTemporaryFile("gcpp-native-build", "log", Log))
    return llvm::createStringError(EC, "cannot create a log file");
  llvm::scope_exit RemoveLog([&] { llvm::sys::fs::remove(Log); });
  std::optional<llvm::StringRef> Redirects[] = {std::nullopt, Log.str(),
                                                Log.str()};
  std::string Error;
  int Status = llvm::sys::ExecuteAndWait(
      B.Ninja, {B.Ninja, "-f", NinjaFile, B.Library}, std::nullopt, Redirects,
      /*SecondsToWait=*/0, /*MemoryLimit=*/0, &Error);
  if (Status == 0)
    return llvm::Error::success();
  std::string Out;
  if (auto Buf = llvm::MemoryBuffer::getFile(Log))
    Out = (*Buf)->getBuffer().trim().str();
  return llvm::createStringError(llvm::inconvertibleErrorCode(), "%s",
                                 (Error.empty() ? Out : Error).c_str());
}

} // namespace clangd
} // namespace clang
