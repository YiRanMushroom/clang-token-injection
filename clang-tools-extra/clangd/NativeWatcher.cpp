//===--- NativeWatcher.cpp - Re-check files when native code changes -----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "NativeWatcher.h"
#include "support/Logger.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/xxhash.h"

namespace clang {
namespace clangd {

NativeWatcher::NativeWatcher(ChangedFn OnChange,
                             std::chrono::milliseconds Period)
    : OnChange(std::move(OnChange)), Period(Period) {}

NativeWatcher::~NativeWatcher() { stop(); }

void NativeWatcher::stop() {
  {
    std::lock_guard<std::mutex> Lock(Mutex);
    Stopped = true;
  }
  CV.notify_all();
  if (Thread.joinable())
    Thread.join();
}

NativeWatcher::Stat NativeWatcher::statFile(llvm::StringRef Path) {
  Stat S;
  llvm::sys::fs::file_status St;
  if (!llvm::sys::fs::status(Path, St) && llvm::sys::fs::exists(St)) {
    S.Exists = true;
    S.MTime = St.getLastModificationTime();
    S.Size = St.getSize();
  }
  return S;
}

uint64_t NativeWatcher::hashFile(llvm::StringRef Path) {
  // Read, not mapped: a mapped file cannot be rewritten on Windows, and the
  // build writes it.
  auto Buf = llvm::MemoryBuffer::getFile(Path, /*IsText=*/false,
                                         /*RequiresNullTerminator=*/false,
                                         /*IsVolatile=*/true);
  if (!Buf)
    return 0;
  return llvm::xxh3_64bits((*Buf)->getBuffer()) | 1;
}

void NativeWatcher::dropUnused() {
  llvm::StringSet<> Used;
  for (const auto &M : Mains)
    for (const std::string &D : M.second)
      Used.insert(D);
  // Erasing invalidates the map's iterators: the keys are collected first.
  llvm::SmallVector<std::string> Unused;
  for (const auto &F : Files)
    if (!Used.contains(F.first()))
      Unused.push_back(F.first().str());
  for (const std::string &Path : Unused)
    Files.erase(Path);
}

void NativeWatcher::observe(PathRef MainFile, std::vector<std::string> Deps) {
  // What a file not watched yet holds now (outside the lock).
  std::vector<std::pair<std::string, Watched>> New;
  {
    std::lock_guard<std::mutex> Lock(Mutex);
    auto It = Mains.find(MainFile);
    if (It != Mains.end() && It->second == Deps)
      return;
    if (Deps.empty() && It == Mains.end())
      return;
    for (const std::string &D : Deps)
      if (!Files.count(D))
        New.push_back({D, {}});
  }
  for (auto &[Path, W] : New) {
    W.Recorded = statFile(Path);
    W.Hash = hashFile(Path);
  }
  std::lock_guard<std::mutex> Lock(Mutex);
  for (auto &[Path, W] : New)
    Files.try_emplace(Path, W);
  if (Deps.empty())
    Mains.erase(MainFile);
  else
    Mains[MainFile] = std::move(Deps);
  dropUnused();
  if (!Mains.empty() && !Thread.joinable() && !Stopped)
    Thread = std::thread([this] { run(); });
}

void NativeWatcher::run() {
  std::unique_lock<std::mutex> Lock(Mutex);
  while (true) {
    CV.wait_for(Lock, Period, [&] { return Stopped; });
    if (Stopped)
      return;
    std::vector<std::pair<std::string, Watched>> Look;
    for (const auto &F : Files)
      Look.push_back({F.first().str(), F.second});
    Lock.unlock();
    // The files whose content changed, with what they hold now; the others
    // with what was seen of them.
    std::vector<std::pair<std::string, Watched>> Seen;
    std::vector<std::string> Changed;
    for (auto &[Path, W] : Look) {
      Stat Now = statFile(Path);
      if (Now == W.Recorded) {
        if (W.Pending) {
          W.Pending.reset();
          Seen.push_back({Path, W});
        }
        continue;
      }
      if (!W.Pending || *W.Pending != Now) {
        // Still being written, maybe: looked at again next time.
        W.Pending = Now;
        Seen.push_back({Path, W});
        continue;
      }
      W.Pending.reset();
      W.Recorded = Now;
      uint64_t Hash = Now.Exists ? hashFile(Path) : 0;
      if (Hash != W.Hash)
        Changed.push_back(Path);
      W.Hash = Hash;
      Seen.push_back({Path, W});
    }
    Lock.lock();
    if (Stopped)
      return;
    for (auto &[Path, W] : Seen) {
      auto It = Files.find(Path);
      if (It != Files.end())
        It->second = W;
    }
    if (Changed.empty())
      continue;
    llvm::StringSet<> ChangedSet;
    for (const std::string &C : Changed)
      ChangedSet.insert(C);
    std::vector<std::string> Rebuild;
    for (const auto &M : Mains)
      if (llvm::any_of(M.second,
                       [&](const std::string &D) { return ChangedSet.contains(D); }))
        Rebuild.push_back(M.first().str());
    if (Rebuild.empty())
      continue;
    log("Native code changed ({0}): rebuilding {1} file(s)", Changed.front(),
        Rebuild.size());
    Lock.unlock();
    OnChange(std::move(Rebuild));
    Lock.lock();
  }
}

} // namespace clangd
} // namespace clang
