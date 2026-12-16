//===--- NativeCallState.h - Process state around a native call -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_NATIVECALLSTATE_H
#define LLVM_CLANG_SEMA_NATIVECALLSTATE_H

#include <memory>

namespace clang::native {

/// recon/spec/behavior.md 4.1: a native call starts in the compiler's working
/// directory, and the changes it makes to the process's working directory or
/// to its signal dispositions do not outlast it. Saved when constructed, put
/// back when destroyed: around each call, in the compiler and in
/// clang-native-helper. The signals are those the compiler relies on
/// (SIGCHLD, SIGPIPE and the interrupts); the others (faults, timers, user
/// signals) a runtime keeps, as in a program: a Java virtual machine handles
/// its own faults and chains to the compiler's handler for the rest.
class CallStateScope {
public:
  CallStateScope();
  ~CallStateScope();
  CallStateScope(const CallStateScope &) = delete;
  CallStateScope &operator=(const CallStateScope &) = delete;

private:
  struct Saved;
  std::unique_ptr<Saved> S;
};

} // namespace clang::native

#endif
