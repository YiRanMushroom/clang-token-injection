//===--- NativeCallGuard.h - Calling native code in the compiler -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The in-process call of native compile-time code (-fnative-calls=in-process,
// recon/spec/behavior.md 4.3), private to SemaNative.cpp.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_SEMA_NATIVECALLGUARD_H
#define LLVM_CLANG_LIB_SEMA_NATIVECALLGUARD_H

namespace clang {
namespace native {

using EntryFn = int (*)(const char *, unsigned long long, char **,
                        unsigned long long *);

/// Calls \p Fn. Native code handles its own exceptions first: an access
/// violation it raises and handles on purpose (a Java virtual machine does)
/// does not reach the compiler. One it leaves unhandled ends the call:
/// \p Exception is then its code (on Windows, an exception of error
/// severity; elsewhere a signal still ends the compilation as a crash), and
/// the result is -1.
int callGuarded(EntryFn Fn, const char *In, unsigned long long N, char **Out,
                unsigned long long *OutN, unsigned long &Exception);

} // namespace native
} // namespace clang

#endif
