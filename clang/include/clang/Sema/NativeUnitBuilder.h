//===--- NativeUnitBuilder.h - Builds native units for Sema -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The builds of native compile-time code (recon/spec/behavior.md 4.1): Sema's
// NativeBuildCache decides what is built and keeps the results; a
// NativeUnitBuilder runs the builds. It is implemented above Sema (it needs
// the driver), in clangNativeBuild, and found through
// NativeUnitBuilderRegistry. A program that runs native calls links
// clangNativeBuild and references clang::ClangNativeBuildAnchorSource, so
// that a static link keeps the registration.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_NATIVEUNITBUILDER_H
#define LLVM_CLANG_SEMA_NATIVEUNITBUILDER_H

#include "clang/Support/Compiler.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Registry.h"
#include <string>
#include <vector>

namespace clang {

class NativeUnitBuilder {
public:
  virtual ~NativeUnitBuilder();

  struct Result {
    /// The commands could be started.
    bool Started = false;
    /// They all succeeded.
    bool Ok = false;
    /// Why a command could not be started.
    std::string Error;
    /// What the driver and the commands wrote (their diagnostics), trailing
    /// white space removed.
    std::string Output;
    /// With a diagnostics file: where the first error the commands reported
    /// is, its file as the compile named it and its line (0: no error).
    std::string FirstErrorFile;
    unsigned FirstErrorLine = 0;
  };

  /// Runs the driver \p Driver (the clang executable) with \p Args, its
  /// arguments without the program name: the commands of the compilation
  /// run as processes, their output in \p OutputFile (read, then removed).
  /// With \p DiagnosticsFile they also serialize their diagnostics there
  /// (--serialize-diagnostics), from which the first error is read (then
  /// removed). Called on several threads at once.
  virtual Result run(llvm::StringRef Driver, llvm::ArrayRef<std::string> Args,
                     llvm::StringRef OutputFile,
                     llvm::StringRef DiagnosticsFile = {}) = 0;
};

/// The builders linked into this program; NativeBuildCache uses the first.
using NativeUnitBuilderRegistry = llvm::Registry<NativeUnitBuilder>;

/// Defined by clangNativeBuild. A program that runs native calls reads it, so
/// that a static link keeps the library's registration:
///   [[maybe_unused]] static int ClangNativeBuildAnchorDest =
///       clang::ClangNativeBuildAnchorSource;
extern CLANG_ABI volatile int ClangNativeBuildAnchorSource;

} // namespace clang

namespace llvm {
extern template class CLANG_TEMPLATE_ABI Registry<clang::NativeUnitBuilder>;
} // namespace llvm

#endif // LLVM_CLANG_SEMA_NATIVEUNITBUILDER_H
