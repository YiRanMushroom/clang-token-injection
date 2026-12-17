// Native code may leave a thread running and a timer signal set after its
// call returns, as a runtime it uses does. The compiler goes on as a program
// would: a library it loaded stays loaded until the compiler ends (the
// thread and the timer's handler ran unloaded code at exit, a crash); the
// helper process goes on reading requests when the timer interrupts it (it
// ended).

// REQUIRES: cxx-stdlib, plugins
// UNSUPPORTED: system-windows
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile rt.cppm -o rt.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c rt.pcm -o rt.o
// RUN: %clangxx %{cxx-stdlib} -shared rt.o -o librt%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=rt.pcm \
// RUN:   -fnative-macro-lib=./librt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=rt.pcm \
// RUN:   -fnative-macro-lib=./librt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp

//--- rt.cppm
module;
#include <meta>
#include <atomic>
#include <csignal>
#include <sys/time.h>
#include <thread>
export module rt;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

// Trivially destroyed: the thread still runs while the process exits.
static std::atomic<long> Spins{0};
static void tick(int) {}

export namespace rt {
@impl int start() {
  // A timer signal every 200 microseconds, without SA_RESTART.
  struct sigaction A = {};
  A.sa_handler = tick;
  sigaction(SIGALRM, &A, nullptr);
  itimerval T = {{0, 200}, {0, 200}};
  setitimer(ITIMER_REAL, &T, nullptr);
  // A thread that never ends, running the library's code.
  std::thread([] {
    for (;;)
      ++Spins;
  }).detach();
  return 1;
}
@impl int again() { return 2; }
} // namespace rt

//--- main.cpp
#include <meta>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace rt {
@nc consteval int start();
@nc consteval int again();
} // namespace rt

static_assert(rt::start() == 1);
static_assert(rt::again() == 2);
static_assert(rt::again() == 2);
// expected-no-diagnostics
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile rt.cppm -o rt.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c rt.pcm -o rt.o
// RUN: %clangxx %{cxx-stdlib} -shared rt.o -o librt%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=rt.pcm \
// RUN:   -fnative-macro-lib=./librt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=rt.pcm \
// RUN:   -fnative-macro-lib=./librt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
