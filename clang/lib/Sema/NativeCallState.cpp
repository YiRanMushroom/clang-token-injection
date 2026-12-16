//===--- NativeCallState.cpp - Process state around a native call ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/NativeCallState.h"
#include <csignal>
#include <string>
#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

using namespace clang::native;

#ifdef _WIN32
// The C runtime's signals the compiler relies on: interrupts.
static constexpr int Signals[] = {SIGINT, SIGTERM, SIGBREAK};

struct CallStateScope::Saved {
  std::wstring Dir;
  void (*Handlers[sizeof(Signals) / sizeof(Signals[0])])(int);
};

CallStateScope::CallStateScope() : S(new Saved) {
  DWORD N = GetCurrentDirectoryW(0, nullptr);
  S->Dir.resize(N);
  S->Dir.resize(GetCurrentDirectoryW(N, S->Dir.data()));
  // The C runtime reads a handler only by setting one.
  for (unsigned I = 0; I != sizeof(Signals) / sizeof(Signals[0]); ++I) {
    S->Handlers[I] = signal(Signals[I], SIG_DFL);
    signal(Signals[I], S->Handlers[I]);
  }
}

CallStateScope::~CallStateScope() {
  if (!S->Dir.empty())
    SetCurrentDirectoryW(S->Dir.c_str());
  for (unsigned I = 0; I != sizeof(Signals) / sizeof(Signals[0]); ++I)
    signal(Signals[I], S->Handlers[I]);
}
#else
/// The signals the compiler relies on: those that come from outside the
/// process (interrupts) or from its own children and pipes. The others
/// (faults, timers, user signals) are the native code's: a runtime raises
/// them for itself, also between calls.
static constexpr int Signals[] = {SIGCHLD, SIGPIPE, SIGINT,
                                  SIGTERM, SIGHUP,  SIGQUIT};
static constexpr unsigned NumSignals = sizeof(Signals) / sizeof(Signals[0]);

struct CallStateScope::Saved {
  int Dir = -1;
  struct sigaction Actions[NumSignals];
};

CallStateScope::CallStateScope() : S(new Saved) {
  S->Dir = ::open(".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  for (unsigned I = 0; I != NumSignals; ++I)
    ::sigaction(Signals[I], nullptr, &S->Actions[I]);
}

CallStateScope::~CallStateScope() {
  if (S->Dir >= 0) {
    (void)::fchdir(S->Dir);
    ::close(S->Dir);
  }
  for (unsigned I = 0; I != NumSignals; ++I)
    ::sigaction(Signals[I], &S->Actions[I], nullptr);
}
#endif
