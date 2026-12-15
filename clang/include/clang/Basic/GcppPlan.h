//===- GcppPlan.h - The plan of a gcpp build (spec 4.6) ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// recon/spec/behavior.md 4.6: what the plan step (clang-scan-deps
// -format=gcpp-plan), the driver and the front end agree on: the logical
// names of the three compiles of a unit and how the plan names files.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_BASIC_GCPPPLAN_H
#define LLVM_CLANG_BASIC_GCPPPLAN_H

#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Path.h"
#include "llvm/TargetParser/Triple.h"
#include <string>

namespace clang {
namespace gcpp {

/// The suffix of a logical name (spec 4.6): `@native` for the native
/// version (compiled for the native machine), `@for-native` for the target
/// version compiled for the native machine, none for the program's compile.
inline llvm::StringRef nameSuffix(bool NativeVersion, bool NativeMachine) {
  if (NativeVersion)
    return "@native";
  return NativeMachine ? "@for-native" : "";
}

/// Splits a logical name into the module name and its version and machine.
/// Returns false for a suffix that is not one of the three.
inline bool parseName(llvm::StringRef Name, llvm::StringRef &Module,
                      bool &NativeVersion, bool &NativeMachine) {
  auto [M, Suffix] = Name.split('@');
  Module = M;
  if (Name.size() == M.size()) {
    NativeVersion = NativeMachine = false;
    return true;
  }
  NativeVersion = Suffix == "native";
  NativeMachine = Suffix == "native" || Suffix == "for-native";
  return NativeVersion || NativeMachine;
}

/// Whether two triples name one machine for native code (4.5, 4.6): the
/// same architecture and system, and with \p Environment the same
/// environment. darwin and macos are one system, as in the effective triple
/// (-print-effective-triple gives macosx for both).
inline bool sameMachine(const llvm::Triple &A, const llvm::Triple &B,
                        bool Environment = true) {
  return A.getArch() == B.getArch() &&
         (A.getOS() == B.getOS() || (A.isMacOSX() && B.isMacOSX())) &&
         (!Environment || A.getEnvironment() == B.getEnvironment());
}

/// Modules of the standard library keep their names: they are compiled by
/// the build system's own mechanism (CMake's import std).
inline bool isStdModule(llvm::StringRef Module) {
  llvm::StringRef Base = Module.split(':').first;
  return Base == "std" || Base.starts_with("std.");
}

/// A compile's file as the plan names it: absolute against \p Directory,
/// without `.` and `..` components, with `/` as the separator.
inline std::string planFile(llvm::StringRef File, llvm::StringRef Directory) {
  llvm::SmallString<256> P(File);
  if (!llvm::sys::path::is_absolute(P)) {
    P = Directory;
    llvm::sys::path::append(P, File);
  }
  llvm::sys::path::remove_dots(P, /*remove_dot_dot=*/true);
  std::string S(P);
  for (char &C : S)
    if (C == '\\')
      C = '/';
  return S;
}

/// The file name of a module file in the native module directory.
inline std::string nativeModuleFileName(llvm::StringRef LogicalName) {
  std::string S = LogicalName.str();
  for (char &C : S)
    if (C == ':')
      C = '-';
  return S + ".pcm";
}

} // namespace gcpp
} // namespace clang

#endif
