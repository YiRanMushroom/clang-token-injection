//===- GcppPlan.h - The plan of a gcpp build (spec 4.6) ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// recon/spec/behavior.md 4.6: what the plan step (clang-scan-deps
// -format=gcpp-plan) and the compiles that read it (-fgcpp-plan=) agree on:
// the logical names of the four compiles of a unit and the name of a
// compile's entry in the plan directory.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_BASIC_GCPPPLAN_H
#define LLVM_CLANG_BASIC_GCPPPLAN_H

#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/MD5.h"
#include "llvm/Support/Path.h"
#include <string>

namespace clang {
namespace gcpp {

/// The suffix of a logical name: after `@` the version when it is not the
/// target version, then `for-<machine>` when the machine is not the version's
/// own, joined by `-`.
inline llvm::StringRef nameSuffix(bool NativeVersion, bool NativeMachine) {
  if (!NativeVersion)
    return NativeMachine ? "@for-native" : "";
  return NativeMachine ? "@native" : "@native-for-program";
}

/// Splits a logical name into the module name and its version and machine.
/// Returns false for a suffix that is not one of the four.
inline bool parseName(llvm::StringRef Name, llvm::StringRef &Module,
                      bool &NativeVersion, bool &NativeMachine) {
  auto [M, Suffix] = Name.split('@');
  Module = M;
  if (Name.size() == M.size()) {
    NativeVersion = NativeMachine = false;
    return true;
  }
  NativeVersion = Suffix == "native" || Suffix == "native-for-program";
  NativeMachine = Suffix == "native" || Suffix == "for-native";
  return NativeVersion || NativeMachine;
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

/// The name of a compile's entry in the plan directory, without `.json`: the
/// lowercase hexadecimal MD5 of "<file>\n<module-version>\n<machine>".
inline std::string planKey(llvm::StringRef File, bool NativeVersion,
                           bool NativeMachine) {
  std::string Text = File.str() + "\n" +
                     (NativeVersion ? "native" : "target") + "\n" +
                     (NativeMachine ? "native" : "program");
  llvm::MD5 H;
  H.update(Text);
  llvm::MD5::MD5Result R;
  H.final(R);
  return std::string(R.digest());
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
