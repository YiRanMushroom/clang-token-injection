//===- GcppVersions.h - The versions of gcpp modules in P1689 ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The dependency scanner's part of building the versions of the program's
// modules (recon/spec/behavior.md 4.5, "Building"): which versions of a unit
// a compile produces, and which it needs.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_CLANG_SCAN_DEPS_GCPPVERSIONS_H
#define LLVM_CLANG_TOOLS_CLANG_SCAN_DEPS_GCPPVERSIONS_H

#include "clang/Tooling/DependencyScanningTool.h"

namespace clang {
namespace gcpp {

/// Rewrites \p Rule, the P1689 rule of \p Command, for the versions of the
/// program's modules when the command uses them (-fgcpp-bmi-dir=): each
/// version of the unit this compile produces is a provided module of its own
/// (logical name <module>@<version>, compiled module file in the bmi
/// directory), the modules each version imports are required, and
/// <object>.gcpp-provides lists the provided ones for the driver. Which
/// versions are needed is worked out from every compile command of the
/// project (-fgcpp-scan-sources=); without them, every version the unit
/// declares is produced. Returns false on errors (diagnosed to \p Errs).
bool rewriteRuleForVersions(tooling::DependencyScanningTool &Tool,
                            const tooling::CompileCommand &Command,
                            llvm::StringRef CWD, tooling::P1689Rule &Rule,
                            llvm::raw_ostream &Errs);

} // namespace gcpp
} // namespace clang

#endif
