//===--- NativeQuiet.h - No dialog boxes from native code -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_NATIVEQUIET_H
#define LLVM_CLANG_SEMA_NATIVEQUIET_H

namespace clang {

/// After a library of native code is loaded (in the compiler, or in
/// clang-native-helper): the C runtimes in the process, its own included,
/// report a failed assertion, abort() and terminate() on stderr, not in a
/// dialog box, and ask no error reporting service to report it: a compiler or
/// helper process has no one to click a dialog away. On Windows; elsewhere
/// nothing.
void quietNativeRuntimes();

} // namespace clang

#endif // LLVM_CLANG_SEMA_NATIVEQUIET_H
