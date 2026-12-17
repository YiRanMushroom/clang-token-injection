// recon/spec/behavior.md 4.4: a lock of the native build cache that cannot be
// taken (an error, not another compiler's lock) does not make a compile wait:
// it builds without the lock, as clang's module cache does. Here the cache's
// lock directory is a file. Once, the compile polled the failing lock for 10
// minutes and then reported it as held by another compiler.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile ct.cppm -o ct.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c ct.pcm -o ct.o
// RUN: %clangxx %{cxx-stdlib} -shared ct.o -o libct%pluginext
// RUN: mkdir cache && touch cache/lock
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=ct.pcm \
// RUN:   -fnative-macro-lib=./libct%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp

//--- ct.cppm
module;
#include <meta>
export module ct;
consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}
export namespace ct {
@impl int answer() { return 42; }
}

//--- main.cpp
// expected-no-diagnostics
#include <meta>
consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}
namespace ct { @nc consteval int answer(); }
static_assert(ct::answer() == 42);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile ct.cppm -o ct.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c ct.pcm -o ct.o
// RUN: %clangxx %{cxx-stdlib} -shared ct.o -o libct%pluginext
// RUN: mkdir cache && touch cache/lock
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=ct.pcm \
// RUN:   -fnative-macro-lib=./libct%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
