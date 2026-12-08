//===--- NativeWatcher.h - Re-check files when native code changes -*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// An open file whose AST ran native compile-time code depends on the native
// libraries and module files of its command (-fnative-macro-lib=,
// -fnative-module-file=), as it depends on its headers. The build rewrites
// them outside the editor, so no event says so: NativeWatcher looks at them
// once a period. When the content of one changed (and the file has been
// left alone for a period: the build has finished writing it), the open
// files that depend on it are given to a callback, which rebuilds them.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANGD_NATIVEWATCHER_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANGD_NATIVEWATCHER_H

#include "support/Path.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/Support/Chrono.h"
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace clang {
namespace clangd {

class NativeWatcher {
public:
  using ChangedFn = std::function<void(std::vector<std::string> MainFiles)>;

  explicit NativeWatcher(
      ChangedFn OnChange,
      std::chrono::milliseconds Period = std::chrono::milliseconds(1000));
  ~NativeWatcher();

  /// \p MainFile, just built, depends on the files \p Deps (absolute); none:
  /// it is no longer watched. From any thread.
  void observe(PathRef MainFile, std::vector<std::string> Deps);
  /// \p MainFile is closed.
  void forget(PathRef MainFile) { observe(MainFile, {}); }
  /// No more callbacks (before what they use goes away).
  void stop();

private:
  struct Stat {
    bool Exists = false;
    llvm::sys::TimePoint<> MTime;
    uint64_t Size = 0;
    bool operator==(const Stat &O) const {
      return Exists == O.Exists && MTime == O.MTime && Size == O.Size;
    }
    bool operator!=(const Stat &O) const { return !(*this == O); }
  };
  struct Watched {
    Stat Recorded;
    uint64_t Hash = 0;
    /// Seen different from Recorded at the last look: changed when it is
    /// the same at the next.
    std::optional<Stat> Pending;
  };
  static Stat statFile(llvm::StringRef Path);
  /// The content hash (0: cannot be read).
  static uint64_t hashFile(llvm::StringRef Path);
  void run();
  /// Forgets the files no open file depends on (Mutex held).
  void dropUnused();

  ChangedFn OnChange;
  std::chrono::milliseconds Period;
  std::mutex Mutex;
  std::condition_variable CV;
  bool Stopped = false;
  llvm::StringMap<std::vector<std::string>> Mains; // GUARDED_BY(Mutex)
  llvm::StringMap<Watched> Files;                   // GUARDED_BY(Mutex)
  std::thread Thread;
};

} // namespace clangd
} // namespace clang

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANGD_NATIVEWATCHER_H
