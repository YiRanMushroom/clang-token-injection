// In-process native calls (the default): native code handles its own
// faults first. A library that raises access violations on purpose and
// handles them (a Java virtual machine does) works in the compiler as in a
// program: here a handler of the native code's own, which chains to the one
// installed before it, as HotSpot's does. (On Windows the compiler's
// vectored handler leaves the exception to the native frames, and a fault
// they leave unhandled is the error err_native_crashed: the Windows smoke
// step.)

// REQUIRES: cxx-stdlib, plugins
// UNSUPPORTED: system-windows
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile own.cppm -o own.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c own.pcm -o own.o
// RUN: %clangxx %{cxx-stdlib} -shared own.o -o libown%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=own.pcm -fnative-macro-lib=./libown%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp

//--- own.cppm
module;
#include <meta>
#include <csetjmp>
#include <csignal>
export module own;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

static sigjmp_buf Recover;
static volatile sig_atomic_t Expecting = 0;
static struct sigaction Previous;

// Handles the fault it raises, passes any other to the handler before it.
static void onSegv(int Sig, siginfo_t *Info, void *Ctx) {
  if (Expecting) {
    Expecting = 0;
    siglongjmp(Recover, 1);
  }
  if (Previous.sa_flags & SA_SIGINFO)
    Previous.sa_sigaction(Sig, Info, Ctx);
  else if (Previous.sa_handler != SIG_DFL && Previous.sa_handler != SIG_IGN)
    Previous.sa_handler(Sig);
}

static int faultAndRecover() {
  if (sigsetjmp(Recover, 1))
    return 42;
  Expecting = 1;
  return *static_cast<volatile int *>(nullptr);
}

export namespace own {
@impl int start() {
  struct sigaction A = {};
  A.sa_sigaction = onSegv;
  A.sa_flags = SA_SIGINFO;
  sigemptyset(&A.sa_mask);
  sigaction(SIGSEGV, &A, &Previous);
  return faultAndRecover();
}
@impl int again() { return faultAndRecover() + 1; }
} // namespace own

//--- main.cpp
#include <meta>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace own {
@nc consteval int start();
@nc consteval int again();
} // namespace own

static_assert(own::start() == 42);
// Its handler stays installed, before the compiler's.
static_assert(own::again() == 43);
static_assert(own::again() == 43);
// expected-no-diagnostics
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile own.cppm -o own.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c own.pcm -o own.o
// RUN: %clangxx %{cxx-stdlib} -shared own.o -o libown%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=own.pcm -fnative-macro-lib=./libown%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
