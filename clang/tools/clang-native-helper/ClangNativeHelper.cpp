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
#include "clang/Sema/NativeLoad.h"
#include "clang/Sema/NativeQuiet.h"
#include "llvm/Support/DynamicLibrary.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <process.h>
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
std::vector<Lib> Libs;
/// Where the libraries find theirs (loadNativeLibrary): the arguments after
/// the parent's.
std::vector<std::string> Dirs;

/// Serves requests until 'Q' or the end of input (true: 'Q'), or, with
/// \p Answer, until the answer 'V' to a query (true: one came).
bool serve(std::string *Answer, int *AnswerStatus) {
  char Kind;
  std::string In;
  while (readMessage(readAll, Kind, In)) {
    if (Kind == Quit)
      std::exit(0);
    if (Kind == clang::native_helper::Answer) {
      if (!Answer)
        return false;
      *AnswerStatus = int(getU32(In, 0));
      *Answer = In.size() > 4 ? In.substr(4) : std::string();
      return true;
    }
    if (Kind == Load) {
      std::string Err;
      llvm::sys::DynamicLibrary DL = clang::loadNativeLibrary(In, Dirs, &Err);
      clang::quietNativeRuntimes();
      if (!DL.isValid()) {
        if (!writeAll(frame(Error, Err)))
          return false;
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
        return false;
      continue;
    }
    if (Kind == Call && In.size() >= 4) {
      uint32_t H = getU32(In, 0);
      std::string Out;
      if (H >= Libs.size() || !Libs[H].Call || !Libs[H].Free) {
        if (!writeAll(frame(Error, "no native entry in that library")))
          return false;
        continue;
      }
      char *Buf = nullptr;
      unsigned long long N = 0;
      std::string Arg = In.substr(4);
      int Status = Libs[H].Call(Arg.data(), Arg.size(), &Buf, &N);
      putU32(Out, uint32_t(Status));
      if (Buf) {
        Out.append(Buf, size_t(N));
        Libs[H].Free(Buf);
      }
      fflush(stdout);
      if (!writeAll(frame(Result, Out)))
        return false;
      continue;
    }
    if (!writeAll(frame(Error, "malformed request")))
      return false;
  }
  return false;
}

/// std::meta::native (4.4): a query of native code goes to the compiler,
/// which answers it ('A', then 'V').
int hostQuery(const char *Q, unsigned long long N, char **Out,
              unsigned long long *OutN) {
  std::string Answer;
  int Status = 1;
  fflush(stdout);
  if (!writeAll(frame(clang::native_helper::Ask, std::string(Q, N))) ||
      !serve(&Answer, &Status))
    std::exit(1);
  char *Buf = static_cast<char *>(std::malloc(Answer.size() + 1));
  if (!Buf)
    return 1;
  std::memcpy(Buf, Answer.data(), Answer.size());
  *Out = Buf;
  *OutN = Answer.size();
  return Status;
}
void hostFree(char *P) { std::free(P); }
using HostFn = int (*)(const char *, unsigned long long, char **,
                       unsigned long long *);
using HostFreeFn = void (*)(char *);
void getHost(HostFn *F, HostFreeFn *Free) {
  *F = hostQuery;
  *Free = hostFree;
}

/// GCPP_NATIVE_HOST: "<process id>:<address of getHost>" (native_query.h).
void setHostVariable() {
  char Buf[64];
#ifdef _WIN32
  snprintf(Buf, sizeof Buf, "%d:%llx", _getpid(),
           (unsigned long long)(uintptr_t)&getHost);
  _putenv_s("GCPP_NATIVE_HOST", Buf);
#else
  snprintf(Buf, sizeof Buf, "%d:%llx", int(getpid()),
           (unsigned long long)(uintptr_t)&getHost);
  setenv("GCPP_NATIVE_HOST", Buf, 1);
#endif
}
} // namespace

int main(int argc, char **argv) {
  if (argc > 1)
    watchParent(argv[1]);
  Dirs.assign(argv + std::min(argc, 2), argv + argc);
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
  setHostVariable();
  serve(nullptr, nullptr);
  return 0;
}
