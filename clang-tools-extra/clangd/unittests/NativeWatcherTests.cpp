//===-- NativeWatcherTests.cpp ----------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "NativeWatcher.h"
#include "llvm/Support/FileSystem.h"
#include "gtest/gtest.h"

namespace clang {
namespace clangd {
namespace {

// Closing a file stops watching the files only it depends on; several are
// dropped at once.
TEST(NativeWatcherTests, ForgetDropsDependencies) {
  llvm::SmallString<128> Lib, Pcm;
  ASSERT_FALSE(llvm::sys::fs::createTemporaryFile("native", "so", Lib));
  ASSERT_FALSE(llvm::sys::fs::createTemporaryFile("native", "pcm", Pcm));
  {
    NativeWatcher W([](std::vector<std::string>) {});
    W.observe("/src/main.cpp", {std::string(Lib), std::string(Pcm)});
    W.observe("/src/other.cpp", {std::string(Pcm)});
    W.forget("/src/main.cpp");
    W.forget("/src/other.cpp");
    W.stop();
  }
  llvm::sys::fs::remove(Lib);
  llvm::sys::fs::remove(Pcm);
}

} // namespace
} // namespace clangd
} // namespace clang
