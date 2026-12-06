//===--- NativeHelper.cpp - Native calls in a separate process ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/NativeHelper.h"
#include "clang/Sema/NativeHelperProtocol.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

using namespace clang;
namespace nh = clang::native_helper;

struct NativeHelper::Process {
#ifdef _WIN32
  HANDLE Proc = nullptr, In = nullptr, Out = nullptr;
#else
  pid_t Pid = -1;
  int In = -1, Out = -1;
#endif
  bool writeAll(const std::string &S) {
    const char *Ptr = S.data();
    size_t N = S.size();
    while (N) {
#ifdef _WIN32
      DWORD W = 0;
      if (!WriteFile(In, Ptr, DWORD(N > (1u << 30) ? 1u << 30 : N), &W,
                     nullptr) ||
          !W)
        return false;
#else
      // Not SIGPIPE when the helper has ended: an error.
#ifdef MSG_NOSIGNAL
      ssize_t W = ::send(In, Ptr, N, MSG_NOSIGNAL);
#else
      ssize_t W = ::send(In, Ptr, N, 0);
#endif
      if (W <= 0)
        return false;
#endif
      Ptr += W;
      N -= size_t(W);
    }
    return true;
  }
  bool readAll(char *Ptr, size_t N) {
    while (N) {
#ifdef _WIN32
      DWORD R = 0;
      if (!ReadFile(Out, Ptr, DWORD(N > (1u << 30) ? 1u << 30 : N), &R,
                    nullptr) ||
          !R)
        return false;
#else
      ssize_t R = ::read(Out, Ptr, N);
      if (R <= 0)
        return false;
#endif
      Ptr += R;
      N -= size_t(R);
    }
    return true;
  }
  ~Process() {
#ifdef _WIN32
    if (In)
      CloseHandle(In);
    if (Out)
      CloseHandle(Out);
    if (Proc) {
      if (WaitForSingleObject(Proc, 2000) != WAIT_OBJECT_0)
        TerminateProcess(Proc, 1);
      CloseHandle(Proc);
    }
#else
    if (In >= 0)
      ::close(In);
    if (Pid > 0) {
      int St;
      // Closing its input ends the helper; one that does not (stuck in
      // native code) is killed.
      for (int I = 0; I != 20; ++I) {
        if (waitpid(Pid, &St, WNOHANG) == Pid)
          return;
        usleep(100 * 1000);
      }
      kill(Pid, SIGKILL);
      waitpid(Pid, &St, 0);
    }
#endif
  }
};

NativeHelper::NativeHelper(std::string Program) : Program(std::move(Program)) {}

NativeHelper::~NativeHelper() {
  if (P)
    P->writeAll(nh::frame(nh::Quit, ""));
  stop();
}

std::string NativeHelper::find() {
  std::string Exe = llvm::sys::fs::getMainExecutable(
      nullptr, reinterpret_cast<void *>(&NativeHelper::find));
  if (Exe.empty())
    return std::string();
  llvm::SmallString<256> Path(llvm::sys::path::parent_path(Exe));
  llvm::sys::path::append(Path, "clang-native-helper");
#ifdef _WIN32
  Path += ".exe";
#endif
  if (!llvm::sys::fs::can_execute(Path))
    return std::string();
  return std::string(Path);
}

void NativeHelper::stop() { P.reset(); }

bool NativeHelper::start(std::string &Err) {
  auto Proc = std::make_unique<Process>();
#ifdef _WIN32
  SECURITY_ATTRIBUTES SA{sizeof(SA), nullptr, TRUE};
  HANDLE ChildIn = nullptr, ChildOut = nullptr;
  if (!CreatePipe(&ChildIn, &Proc->In, &SA, 0) ||
      !CreatePipe(&Proc->Out, &ChildOut, &SA, 0)) {
    Err = "cannot create a pipe";
    return false;
  }
  SetHandleInformation(Proc->In, HANDLE_FLAG_INHERIT, 0);
  SetHandleInformation(Proc->Out, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOW SI{};
  SI.cb = sizeof(SI);
  SI.dwFlags = STARTF_USESTDHANDLES;
  SI.hStdInput = ChildIn;
  SI.hStdOutput = ChildOut;
  SI.hStdError = GetStdHandle(STD_ERROR_HANDLE);
  PROCESS_INFORMATION PI{};
  std::wstring Wide;
  if (!llvm::ConvertUTF8toWide(Program, Wide)) {
    CloseHandle(ChildIn);
    CloseHandle(ChildOut);
    Err = "bad path";
    return false;
  }
  std::wstring Cmd = L"\"" + Wide + L"\"";
  BOOL Ok = CreateProcessW(nullptr, Cmd.data(), nullptr, nullptr, TRUE,
                           CREATE_NO_WINDOW, nullptr, nullptr, &SI, &PI);
  CloseHandle(ChildIn);
  CloseHandle(ChildOut);
  if (!Ok) {
    Err = "cannot start " + Program;
    return false;
  }
  CloseHandle(PI.hThread);
  Proc->Proc = PI.hProcess;
#else
  // One stream socket: the helper's standard input and output.
  int Sock[2];
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, Sock)) {
    Err = "cannot create a socket pair";
    return false;
  }
#ifdef SO_NOSIGPIPE
  int One = 1;
  setsockopt(Sock[0], SOL_SOCKET, SO_NOSIGPIPE, &One, sizeof One);
#endif
  posix_spawn_file_actions_t FA;
  posix_spawn_file_actions_init(&FA);
  posix_spawn_file_actions_adddup2(&FA, Sock[1], 0);
  posix_spawn_file_actions_adddup2(&FA, Sock[1], 1);
  posix_spawn_file_actions_addclose(&FA, Sock[0]);
  posix_spawn_file_actions_addclose(&FA, Sock[1]);
  char *Argv[] = {const_cast<char *>(Program.c_str()), nullptr};
  pid_t Pid;
  int R = posix_spawn(&Pid, Program.c_str(), &FA, nullptr, Argv, environ);
  posix_spawn_file_actions_destroy(&FA);
  ::close(Sock[1]);
  if (R) {
    ::close(Sock[0]);
    Err = "cannot start " + Program;
    return false;
  }
  Proc->Pid = Pid;
  Proc->In = Proc->Out = Sock[0];
#endif
  P = std::move(Proc);
  // The libraries of the helper before: the same handles again.
  for (const std::string &L : Loaded) {
    char K;
    std::string Reply;
    if (!P->writeAll(nh::frame(nh::Load, L)) ||
        !nh::readMessage([&](char *B, size_t N) { return P->readAll(B, N); },
                         K, Reply) ||
        K != nh::Loaded) {
      Err = "cannot load " + L + " again" +
            (K == nh::Error ? ": " + Reply : std::string());
      stop();
      return false;
    }
  }
  return true;
}

bool NativeHelper::request(char Kind, const std::string &Payload,
                           char &ReplyKind, std::string &Reply,
                           std::string &Err) {
  if (!P && !start(Err))
    return false;
  if (!P->writeAll(nh::frame(Kind, Payload)) ||
      !nh::readMessage([&](char *B, size_t N) { return P->readAll(B, N); },
                       ReplyKind, Reply)) {
    stop();
    Err = "the helper process ended";
    return false;
  }
  return true;
}

bool NativeHelper::load(llvm::StringRef Path, uint32_t &Handle,
                        std::string &Err) {
  char K;
  std::string Reply;
  if (!request(nh::Load, Path.str(), K, Reply, Err))
    return false;
  if (K != nh::Loaded) {
    Err = Reply;
    return false;
  }
  Handle = nh::getU32(Reply, 0);
  Loaded.push_back(Path.str());
  return true;
}

bool NativeHelper::call(uint32_t Handle, llvm::StringRef In, int &Status,
                        std::string &Out, std::string &Err, bool &Crashed) {
  Crashed = false;
  std::string Payload;
  nh::putU32(Payload, Handle);
  Payload += In.str();
  char K;
  std::string Reply;
  if (!P && !start(Err))
    return false;
  if (!request(nh::Call, Payload, K, Reply, Err)) {
    Crashed = true;
    return false;
  }
  if (K != nh::Result || Reply.size() < 4) {
    Err = K == nh::Error ? Reply : "malformed reply";
    return false;
  }
  Status = int(nh::getU32(Reply, 0));
  Out = Reply.substr(4);
  return true;
}
