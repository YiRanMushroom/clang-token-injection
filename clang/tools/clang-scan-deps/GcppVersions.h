//===- GcppVersions.h - The versions of gcpp modules in P1689 ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The dependency scanner's part of building gcpp programs
// (recon/spec/behavior.md 4.6): the logical names of a compile's version
// and machine, and the plan step.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_CLANG_SCAN_DEPS_GCPPVERSIONS_H
#define LLVM_CLANG_TOOLS_CLANG_SCAN_DEPS_GCPPVERSIONS_H

#include "clang/Tooling/DependencyScanningTool.h"

namespace clang {
namespace gcpp {

/// Whether \p A is a build system's module map of a compile (CMake's
/// `@<object>.modmap`): written per compile, after the plan, and naming the
/// program's module files. The plan step reads the commands without it.
inline bool isModuleMap(llvm::StringRef A) {
  return A.starts_with("@") && A.ends_with(".modmap");
}

/// Renames the P1689 rule \p Rule of \p Command for its version and machine
/// (-fmodule-version=, -fnative-machine). Returns false on errors
/// (diagnosed to \p Errs).
bool rewriteRule(const tooling::CompileCommand &Command, llvm::StringRef CWD,
                 tooling::P1689Rule &Rule, llvm::raw_ostream &Errs);

/// The plan step (-format=gcpp-plan, spec 4.6): reads \p Commands, the
/// entries of the compilation database \p DatabasePath as clang-scan-deps
/// expanded and inferred them (response files, target, driver mode), and
/// \p TargetsPath (targets.json), and writes <Dir>/plan.json and <Dir>/plan.d,
/// each only when its content changed. Returns false on errors.
bool writePlan(tooling::DependencyScanningTool &Tool,
               llvm::ArrayRef<tooling::CompileCommand> Commands,
               llvm::StringRef DatabasePath, llvm::StringRef TargetsPath,
               llvm::StringRef Dir, llvm::raw_ostream &Errs);

} // namespace gcpp
} // namespace clang

#endif
