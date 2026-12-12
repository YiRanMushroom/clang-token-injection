// recon/spec/behavior.md 4.1: a compilation with -fnative-module-file= that
// makes no native call still finishes the precompiled header it started in
// the background before it exits (cc1 runs with -disable-free): the header is
// in the cache, no lock is left, and the next compilation uses it at once.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib} -shared m.o -o libm%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=m.pcm -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only nocall.cpp
// RUN: ls %t/cache/obj/*.pch | count 1
// RUN: ls %t/cache/lock | count 0
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=m.pcm -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
// RUN: ls %t/cache/obj/*.pch | count 1
// RUN: ls %t/cache/lock | count 0

//--- m.cppm
module;
#include <meta>
export module m;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

export namespace m {
@impl int f() { return 7; }
} // namespace m

//--- nocall.cpp
int x;

//--- main.cpp
// expected-no-diagnostics
#include <meta>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace m {
@nc consteval int f();
} // namespace m

static_assert(m::f() == 7);
