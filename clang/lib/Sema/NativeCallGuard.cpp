//===--- NativeCallGuard.cpp - Calling native code in the compiler --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// On Windows with structured exception handling (MSVC, or clang with
// -fms-extensions, which CMakeLists.txt gives this file for MinGW), the call
// has a frame handler: it runs after the frames of the native code, for what
// they leave unhandled. The vectored handler of crash recovery, which would
// see an exception before them, leaves it alone meanwhile
// (CrashRecoveryContext::ForeignCodeScope).
//
//===----------------------------------------------------------------------===//

#include "NativeCallGuard.h"
#include "llvm/Support/CrashRecoveryContext.h"

#if defined(_WIN32) && (defined(_MSC_VER) || defined(__clang__))
#define CLANG_NATIVE_CALL_SEH 1
#include <windows.h>
#endif

using namespace clang;

#ifdef CLANG_NATIVE_CALL_SEH
/// An exception of error severity (0xC...), the class of access violations
/// and other crashes, in the native code. C++ exceptions (MSVC's 0xE06D7363,
/// libgcc's 0x20474343) and the 0xE... of sys::Process::Exit are not, nor is a
/// crash of the compiler answering a query of the native code (hostQuery in
/// SemaNativeQuery.cpp leaves the ForeignCodeScope): crash recovery's.
static int crashFilter(unsigned long Code) {
  return (Code >> 28) == 0xC && llvm::CrashRecoveryContext::isInForeignCode()
             ? EXCEPTION_EXECUTE_HANDLER
             : EXCEPTION_CONTINUE_SEARCH;
}

// No object with a destructor here: a function with __try may not unwind
// one.
static int callWithHandler(native::EntryFn Fn, const char *In,
                           unsigned long long N, char **Out,
                           unsigned long long *OutN, unsigned long &Exception) {
  __try {
    return Fn(In, N, Out, OutN);
  } __except (crashFilter(GetExceptionCode())) {
    Exception = GetExceptionCode();
    return -1;
  }
}
#endif

int native::callGuarded(EntryFn Fn, const char *In, unsigned long long N,
                        char **Out, unsigned long long *OutN,
                        unsigned long &Exception) {
  Exception = 0;
#ifdef CLANG_NATIVE_CALL_SEH
  llvm::CrashRecoveryContext::ForeignCodeScope Scope;
  return callWithHandler(Fn, In, N, Out, OutN, Exception);
#else
  return Fn(In, N, Out, OutN);
#endif
}
