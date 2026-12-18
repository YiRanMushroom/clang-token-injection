//===--- NativeBuild.h - Native code builds for a saved file -----*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// gcpp (spec 18.3, "clangd builds what it needs"): when a file with native code
// is saved, clangd builds that module's native library with the build's own
// step (gcpp/native.ninja of the gcpp CMake package, that library only). The
// build directory's gcpp/build.lock keeps clangd and the user's build from
// writing it at once (gcppConfig.cmake takes it around the same step).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANGD_NATIVEBUILD_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANGD_NATIVEBUILD_H

#include "support/Path.h"
#include "clang/Tooling/CompilationDatabase.h"
#include "llvm/Support/Error.h"
#include <optional>
#include <string>

namespace clang {
namespace clangd {

/// The native library a source file is compiled into, and how the build
/// makes it.
struct NativeBuild {
  /// The build directory's gcpp directory (plan.json, native.ninja).
  std::string Dir;
  /// The build's Ninja (CMAKE_MAKE_PROGRAM).
  std::string Ninja;
  /// What is built: the module the file provides, or the target.
  std::string Name;
  /// The library, a target of native.ninja.
  std::string Library;
};

/// The native library \p File (built with \p Cmd) goes into, from the plan of
/// its CMake build directory; std::nullopt if it has no native code.
std::optional<NativeBuild> nativeBuildFor(PathRef File,
                                          const tooling::CompileCommand &Cmd);
/// The native library of module \p Module, from the plan of the CMake build
/// directory of \p Cmd (a file that uses it); std::nullopt if none.
std::optional<NativeBuild>
nativeBuildForModule(llvm::StringRef Module, const tooling::CompileCommand &Cmd);

/// The lock file of a build directory's gcpp directory \p Dir.
std::string nativeBuildLock(llvm::StringRef Dir);

/// Builds \p B's library, holding the build directory's lock; the error has
/// what the build printed.
llvm::Error runNativeBuild(const NativeBuild &B);

} // namespace clangd
} // namespace clang

#endif
