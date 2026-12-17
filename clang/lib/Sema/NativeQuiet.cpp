//===--- NativeQuiet.cpp - No dialog boxes from native code ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/NativeQuiet.h"
#ifdef _WIN32
#include <initializer_list>
#include <windows.h>

/// abort() in native code: a crash of the compiler, reported as one (as
/// LLVM's own SIGABRT handler does), not a quiet exit of its process.
static void trapOnAbort(int) { __builtin_trap(); }
#endif

void clang::quietNativeRuntimes() {
#ifdef _WIN32
  // Through each runtime's own exports (the compiler's settings are those of
  // its runtime only): _set_abort_behavior(0, _WRITE_ABORT_MSG |
  // _CALL_REPORTFAULT), _set_error_mode(_OUT_TO_STDERR), and in the debug
  // runtime the reports of _CRT_ERROR and _CRT_ASSERT to stderr
  // (_CRTDBG_MODE_FILE, _CRTDBG_FILE_STDERR); signal(SIGABRT, trapOnAbort).
  using AbortBehaviorFn = unsigned (*)(unsigned, unsigned);
  using ErrorModeFn = int (*)(int);
  using ReportModeFn = int (*)(int, int);
  using ReportFileFn = void *(*)(int, void *);
  using SignalFn = void (*(*)(int, void (*)(int)))(int);
  for (const wchar_t *Name :
       {L"ucrtbase.dll", L"ucrtbased.dll", L"msvcrt.dll"}) {
    HMODULE M = GetModuleHandleW(Name);
    if (!M)
      continue;
    if (auto F = reinterpret_cast<AbortBehaviorFn>(
            GetProcAddress(M, "_set_abort_behavior")))
      F(0, 0x1 | 0x2);
    if (auto F =
            reinterpret_cast<ErrorModeFn>(GetProcAddress(M, "_set_error_mode")))
      F(1);
    auto Mode =
        reinterpret_cast<ReportModeFn>(GetProcAddress(M, "_CrtSetReportMode"));
    auto File =
        reinterpret_cast<ReportFileFn>(GetProcAddress(M, "_CrtSetReportFile"));
    if (auto F = reinterpret_cast<SignalFn>(GetProcAddress(M, "signal")))
      F(22, trapOnAbort);
    if (Mode && File)
      for (int Type : {1, 2}) {
        Mode(Type, 1);
        File(Type, reinterpret_cast<void *>(-5));
      }
  }
#endif
}
