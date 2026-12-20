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
#include "llvm/Support/IOSandbox.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Program.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <cstring>
#include <poll.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

using namespace clang;
namespace nh = clang::native_helper;

static std::function<bool()> &interruptCheck() {
  static std::function<bool()> Check;
  return Check;
}

void NativeHelper::setInterruptCheck(std::function<bool()> Check) {
  interruptCheck() = std::move(Check);
}

struct NativeHelper::Process {
#ifdef _WIN32
  HANDLE Proc = nullptr, In = nullptr, Out = nullptr;
#else
  pid_t Pid = -1;
  int In = -1, Out = -1;
#endif
  bool Kill = false;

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
  /// Waits until the reply can be read (or the helper has ended); false when
  /// the interrupt check said to stop first. Without a check, at once: the
  /// read blocks.
  bool waitForReply() {
    const std::function<bool()> &Check = interruptCheck();
    if (!Check)
      return true;
#ifdef _WIN32
    // Anonymous pipes cannot be waited on: peek, sleeping a little longer
    // each time (at most 50 ms), so that quick calls stay quick.
    for (DWORD Sleep = 0;; Sleep = Sleep ? (Sleep < 50 ? Sleep * 2 : 50) : 1) {
      DWORD Avail = 0;
      if (!PeekNamedPipe(Out, nullptr, 0, nullptr, &Avail, nullptr) || Avail)
        return true;
      if (Check())
        return false;
      ::Sleep(Sleep);
    }
#else
    for (;;) {
      pollfd FD{Out, POLLIN, 0};
      if (::poll(&FD, 1, 100) != 0)
        return true;
      if (Check())
        return false;
    }
#endif
  }
#ifdef _WIN32
  /// Starts \p Program (the helper) with pipes for its standard input and
  /// output and \p LibraryDirs, where it looks for the libraries' DLLs; false
  /// with the reason in \p Why.
  bool spawn(const std::string &Program,
             llvm::ArrayRef<std::string> LibraryDirs, std::string &Why) {
    SECURITY_ATTRIBUTES SA{sizeof(SA), nullptr, TRUE};
    HANDLE ChildIn = nullptr, ChildOut = nullptr;
    if (!CreatePipe(&ChildIn, &In, &SA, 0) ||
        !CreatePipe(&Out, &ChildOut, &SA, 0)) {
      Why = "cannot create a pipe";
      return false;
    }
    SetHandleInformation(In, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(Out, HANDLE_FLAG_INHERIT, 0);
    // The helper ends when this process does: it waits on this handle.
    HANDLE Self = nullptr;
    DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(),
                    GetCurrentProcess(), &Self, SYNCHRONIZE, TRUE, 0);
    Why = createHelper(Program, LibraryDirs, Self, ChildIn, ChildOut);
    // The helper has its own copies of these.
    CloseHandle(ChildIn);
    CloseHandle(ChildOut);
    if (Self)
      CloseHandle(Self);
    return Why.empty();
  }

  /// Creates the helper's process, which inherits \p Self (this process),
  /// \p ChildIn and \p ChildOut; the reason it failed, or "".
  std::string createHelper(const std::string &Program,
                           llvm::ArrayRef<std::string> LibraryDirs, HANDLE Self,
                           HANDLE ChildIn, HANDLE ChildOut) {
    // The helper's arguments: this process's handle, then the library
    // directories.
    std::string Handle = std::to_string(reinterpret_cast<uintptr_t>(Self));
    std::vector<llvm::StringRef> Args{Program, Handle};
    Args.insert(Args.end(), LibraryDirs.begin(), LibraryDirs.end());
    llvm::ErrorOr<std::wstring> Cmd =
        llvm::sys::flattenWindowsCommandLine(Args);
    if (!Cmd)
      return "bad path";
    STARTUPINFOW SI{};
    SI.cb = sizeof(SI);
    SI.dwFlags = STARTF_USESTDHANDLES;
    SI.hStdInput = ChildIn;
    SI.hStdOutput = ChildOut;
    SI.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION PI{};
    if (!CreateProcessW(nullptr, Cmd->data(), nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &SI, &PI))
      return "error " + std::to_string(GetLastError());
    CloseHandle(PI.hThread);
    Proc = PI.hProcess;
    return "";
  }
#else
  /// Starts \p Program (the helper) with one end of a socket pair as its
  /// standard input and output; false with the reason in \p Why. The
  /// libraries find their dependencies by their own run paths: the helper
  /// gets no library directories.
  bool spawn(const std::string &Program, llvm::ArrayRef<std::string>,
             std::string &Why) {
    int Sock[2];
    if (!socketPair(Sock)) {
      Why = "cannot create a socket pair";
      return false;
    }
    posix_spawn_file_actions_t FA;
    posix_spawn_file_actions_init(&FA);
    posix_spawn_file_actions_adddup2(&FA, Sock[1], 0);
    posix_spawn_file_actions_adddup2(&FA, Sock[1], 1);
    posix_spawn_file_actions_addclose(&FA, Sock[0]);
    posix_spawn_file_actions_addclose(&FA, Sock[1]);
    // The helper ends when this process does: it watches for another parent.
    std::string Parent = std::to_string(getpid());
    char *Argv[] = {const_cast<char *>(Program.c_str()),
                    const_cast<char *>(Parent.c_str()), nullptr};
    pid_t Child;
    int R = posix_spawn(&Child, Program.c_str(), &FA, nullptr, Argv, environ);
    posix_spawn_file_actions_destroy(&FA);
    ::close(Sock[1]);
    if (R) {
      ::close(Sock[0]);
      Why = strerror(R);
      return false;
    }
    Pid = Child;
    In = Out = Sock[0];
    return true;
  }

  /// One stream socket pair, not inherited by other programs started
  /// meanwhile (the helper must see its end close); writes to it raise no
  /// SIGPIPE where the platform can say so.
  static bool socketPair(int (&Sock)[2]) {
#ifdef SOCK_CLOEXEC
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, Sock))
      return false;
#else
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, Sock))
      return false;
#endif
#ifdef SO_NOSIGPIPE
    int One = 1;
    setsockopt(Sock[0], SOL_SOCKET, SO_NOSIGPIPE, &One, sizeof One);
#endif
    return true;
  }
#endif

  /// Loads the library \p Library again (a helper started again gets the
  /// libraries of the one before, under the same handles); false with the
  /// reason in \p Error.
  bool reload(const std::string &Library, std::string &Error) {
    char K = 0;
    std::string Reply;
    if (writeAll(nh::frame(nh::Load, Library)) &&
        nh::readMessage([&](char *B, size_t N) { return readAll(B, N); }, K,
                        Reply) &&
        K == nh::Loaded)
      return true;
    Error = K == nh::Error ? Reply : "the helper process ended";
    return false;
  }

  ~Process() {
#ifdef _WIN32
    if (Kill && Proc)
      TerminateProcess(Proc, 1);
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
    if (Kill && Pid > 0)
      kill(Pid, SIGKILL);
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

NativeHelper::NativeHelper(std::string Program,
                           std::vector<std::string> LibraryDirs)
    : Program(std::move(Program)), LibraryDirs(std::move(LibraryDirs)) {}

NativeHelper::~NativeHelper() {
  if (P)
    P->writeAll(nh::frame(nh::Quit, ""));
  stop();
}

std::string NativeHelper::path() {
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  std::string Exe = llvm::sys::fs::getMainExecutable(
      nullptr, reinterpret_cast<void *>(&NativeHelper::find));
  llvm::SmallString<256> Path(llvm::sys::path::parent_path(Exe));
  llvm::sys::path::append(Path, "clang-native-helper");
#ifdef _WIN32
  Path += ".exe";
#endif
  return std::string(Path);
}

std::string NativeHelper::find() {
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  std::string Path = path();
  if (!llvm::sys::fs::can_execute(Path))
    return std::string();
  return Path;
}

void NativeHelper::stop(bool Kill) {
  if (P)
    P->Kill = Kill;
  P.reset();
}

bool NativeHelper::start(llvm::StringRef ForLibrary, Failure &F) {
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  auto Proc = std::make_unique<Process>();
  // Failing to start is failing to load the library it was started for, as
  // in this process.
  std::string Why;
  if (!Proc->spawn(Program, LibraryDirs, Why)) {
    F.Kind = Failure::Load;
    F.Library = ForLibrary.str();
    F.Message = "cannot start the helper process '" + Program + "': " + Why;
    return false;
  }
  P = std::move(Proc);
  for (const std::string &L : Loaded) {
    std::string Error;
    if (P->reload(L, Error))
      continue;
    F.Kind = Failure::Load;
    F.Library = L;
    F.Message = Error;
    stop(true);
    return false;
  }
  return true;
}

bool NativeHelper::request(char Kind, const std::string &Payload,
                           llvm::StringRef Library, char &ReplyKind,
                           std::string &Reply, Failure &F) {
  if (!P && !start(Library, F))
    return false;
  if (!P->writeAll(nh::frame(Kind, Payload))) {
    stop(true);
    F.Kind = Failure::Other;
    F.Message = "the helper process ended";
    return false;
  }
  if (!P->waitForReply()) {
    stop(true);
    F.Kind = Failure::Interrupted;
    return false;
  }
  if (!nh::readMessage([&](char *B, size_t N) { return P->readAll(B, N); },
                       ReplyKind, Reply)) {
    stop(true);
    F.Kind = Failure::Other;
    F.Message = "the helper process ended";
    return false;
  }
  return true;
}

bool NativeHelper::load(llvm::StringRef Path, uint32_t &Handle, Failure &F) {
  char K;
  std::string Reply;
  if (!request(nh::Load, Path.str(), Path, K, Reply, F)) {
    if (F.Kind == Failure::Other) {
      F.Kind = Failure::Load;
      F.Library = Path.str();
    }
    return false;
  }
  if (K != nh::Loaded) {
    F.Kind = Failure::Load;
    F.Library = Path.str();
    F.Message = Reply;
    return false;
  }
  Handle = nh::getU32(Reply, 0);
  Loaded.push_back(Path.str());
  return true;
}

bool NativeHelper::call(uint32_t Handle, llvm::StringRef In, int &Status,
                        std::string &Out, Failure &F, const AskFn &Ask) {
  std::string Payload;
  nh::putU32(Payload, Handle);
  Payload += In.str();
  char K;
  std::string Reply;
  llvm::StringRef Library =
      Handle < Loaded.size() ? llvm::StringRef(Loaded[Handle]) : "";
  if (!request(nh::Call, Payload, Library, K, Reply, F)) {
    // Started and asked: it ended during the call.
    if (F.Kind == Failure::Other)
      F.Kind = Failure::Crashed;
    return false;
  }
  // Queries of the native code, answered until the result comes.
  while (K == nh::Ask) {
    std::string Answer;
    int AskStatus = 1;
    if (Ask)
      AskStatus = Ask(Reply, Answer);
    else
      Answer = "std::meta::native: the compiler answers no query here";
    std::string A;
    nh::putU32(A, uint32_t(AskStatus));
    A += Answer;
    if (!P) {
      F.Kind = Failure::Crashed;
      return false;
    }
    if (!request(nh::Answer, A, Library, K, Reply, F)) {
      if (F.Kind == Failure::Other)
        F.Kind = Failure::Crashed;
      return false;
    }
  }
  if (K != nh::Result || Reply.size() < 4) {
    F.Kind = Failure::Other;
    F.Message = K == nh::Error ? Reply : "malformed reply";
    return false;
  }
  Status = int(nh::getU32(Reply, 0));
  Out = Reply.substr(4);
  return true;
}
