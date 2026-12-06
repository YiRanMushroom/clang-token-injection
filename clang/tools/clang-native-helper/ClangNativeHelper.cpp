//===--- ClangNativeHelper.cpp - Native calls in a separate process -------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// clang-native-helper: runs native compile-time code for the compiler or
// clangd (-fnative-calls=isolated), so that a crash or a hang of that code
// does not take the compiler down. It loads the libraries it is told to and
// calls their generated entries; the protocol is in
// clang/Sema/NativeHelperProtocol.h. The protocol runs over a copy of the
// standard output made at start; the standard output itself then goes to
// the standard error, so that what native code prints does not get into it.
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/NativeHelperProtocol.h"
#include "llvm/Support/DynamicLibrary.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <chrono>
#include <unistd.h>
#endif

using namespace clang::native_helper;

namespace {
int ProtoIn = 0, ProtoOut = 1;

bool readAll(char *P, size_t N) {
  while (N) {
#ifdef _WIN32
    int R = _read(ProtoIn, P, unsigned(N > (1u << 30) ? 1u << 30 : N));
#else
    ssize_t R = ::read(ProtoIn, P, N);
#endif
    if (R <= 0)
      return false;
    P += R;
    N -= size_t(R);
  }
  return true;
}

bool writeAll(const std::string &S) {
  const char *P = S.data();
  size_t N = S.size();
  while (N) {
#ifdef _WIN32
    int R = _write(ProtoOut, P, unsigned(N > (1u << 30) ? 1u << 30 : N));
#else
    ssize_t R = ::write(ProtoOut, P, N);
#endif
    if (R <= 0)
      return false;
    P += R;
    N -= size_t(R);
  }
  return true;
}

using EntryFn = int (*)(const char *, unsigned long long, char **,
                        unsigned long long *);
using FreeFn = void (*)(char *);
struct Lib {
  EntryFn Call = nullptr;
  FreeFn Free = nullptr;
};
/// The helper ends when the program that started it does, even while native
/// code runs (it may never return). argv[1]: on Windows, a handle of the
/// parent process, inherited; elsewhere its process ID, which stops being
/// the parent's when the parent ends.
void watchParent(const char *Arg) {
#ifdef _WIN32
  HANDLE Parent = reinterpret_cast<HANDLE>(
      static_cast<uintptr_t>(std::strtoull(Arg, nullptr, 10)));
  if (!Parent)
    return;
  std::thread([Parent] {
    if (WaitForSingleObject(Parent, INFINITE) == WAIT_OBJECT_0)
      TerminateProcess(GetCurrentProcess(), 1);
  }).detach();
#else
  pid_t Parent = pid_t(std::strtoll(Arg, nullptr, 10));
  if (Parent <= 0)
    return;
  std::thread([Parent] {
    while (getppid() == Parent)
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    _exit(1);
  }).detach();
#endif
}
} // namespace

int main(int argc, char **argv) {
  if (argc > 1)
    watchParent(argv[1]);
#ifdef _WIN32
  _setmode(0, _O_BINARY);
  _setmode(1, _O_BINARY);
  ProtoIn = 0;
  ProtoOut = _dup(1);
  _dup2(2, 1);
  SetStdHandle(STD_OUTPUT_HANDLE, GetStdHandle(STD_ERROR_HANDLE));
  // A crash of native code ends this process without a dialog.
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#else
  ProtoIn = 0;
  ProtoOut = dup(1);
  dup2(2, 1);
#endif
  std::vector<Lib> Libs;
  char Kind;
  std::string In;
  while (readMessage(readAll, Kind, In)) {
    if (Kind == Quit)
      return 0;
    if (Kind == Load) {
      std::string Err;
      llvm::sys::DynamicLibrary DL =
          llvm::sys::DynamicLibrary::getPermanentLibrary(In.c_str(), &Err);
      if (!DL.isValid()) {
        if (!writeAll(frame(Error, Err)))
          return 1;
        continue;
      }
      Lib L;
      L.Call = reinterpret_cast<EntryFn>(
          DL.getAddressOfSymbol("__tin_native_entry"));
      L.Free =
          reinterpret_cast<FreeFn>(DL.getAddressOfSymbol("__tin_native_free"));
      std::string Out;
      putU32(Out, uint32_t(Libs.size()));
      Libs.push_back(L);
      if (!writeAll(frame(Loaded, Out)))
        return 1;
      continue;
    }
    if (Kind == Call && In.size() >= 4) {
      uint32_t H = getU32(In, 0);
      std::string Out;
      if (H >= Libs.size() || !Libs[H].Call || !Libs[H].Free) {
        if (!writeAll(frame(Error, "no native entry in that library")))
          return 1;
        continue;
      }
      char *Buf = nullptr;
      unsigned long long N = 0;
      int Status = Libs[H].Call(In.data() + 4, In.size() - 4, &Buf, &N);
      putU32(Out, uint32_t(Status));
      if (Buf) {
        Out.append(Buf, size_t(N));
        Libs[H].Free(Buf);
      }
      fflush(stdout);
      if (!writeAll(frame(Result, Out)))
        return 1;
      continue;
    }
    if (!writeAll(frame(Error, "malformed request")))
      return 1;
  }
  return 0;
}
