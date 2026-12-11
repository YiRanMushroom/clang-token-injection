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

/// Renames the P1689 rule \p Rule of \p Command for its version and machine
/// (-fmodule-version=, -fnative-machine) and applies its plan entry
/// (-fgcpp-plan=): a compile the plan does not need provides its name and
/// requires nothing. \p PlanEntry is set to the plan entry read, an input of
/// the scan. Returns false on errors (diagnosed to \p Errs).
bool rewriteRule(const tooling::CompileCommand &Command, llvm::StringRef CWD,
                 tooling::P1689Rule &Rule, std::string &PlanEntry,
                 llvm::raw_ostream &Errs);

/// The plan step (-format=gcpp-plan): reads the compilation database
/// \p DatabasePath and writes \p OutputPath (plan.json), one entry file per
/// compile in \p PlanDir, the dependency file \p DepFile (if given), and
/// removes stale files from \p NativeModuleDir (if given). Every file is
/// written only when its content changed. Returns false on errors.
bool writePlan(tooling::DependencyScanningTool &Tool,
               llvm::StringRef DatabasePath, llvm::StringRef OutputPath,
               llvm::StringRef PlanDir, llvm::StringRef DepFile,
               llvm::StringRef NativeModuleDir, llvm::raw_ostream &Errs);

} // namespace gcpp
} // namespace clang

#endif
