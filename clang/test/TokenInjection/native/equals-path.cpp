// recon/spec/behavior.md 4.1: a native compile that failed is kept as failed
// until its source, its options or one of its inputs changes. The module
// files it read are named by -fmodule-file=<name>=<file>, split at the first
// = as the compiler splits it: a path with = in it is the module file itself.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && mkdir -p "%t/d=1" && split-file %s "%t/d=1" && cd "%t/d=1"
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -DV=1 --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib} -shared m.o -o libm%pluginext
// The generated code instantiates m::g<int>, which fails for V=1.
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file="%t/d=1/m.pcm" -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path="%t/d=1/cache" -fsyntax-only main.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=FAIL
// FAIL: static assertion failed
// The failure is recorded with the module file it read, by its whole path.
// RUN: head -n 1 cache/failed/* | tr '\t' '\n' | grep -Fx "%t/d=1/m.pcm"
// The module is fixed: the failure is not kept.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -DV=2 --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib} -shared m.o -o libm%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file="%t/d=1/m.pcm" -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path="%t/d=1/cache" -fsyntax-only -Xclang -verify main.cpp

//--- m.cppm
module;
#include <meta>
export module m;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

export namespace m {
@impl template <class T> int g(T t) {
  static_assert(sizeof(T) * V == 8);
  return int(t);
}
} // namespace m

//--- main.cpp
// expected-no-diagnostics
#include <meta>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace m {
@nc template <class T> consteval int g(T t);
} // namespace m

static_assert(m::g(1) == 1);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && mkdir -p "%t/d=1" && split-file %s "%t/d=1" && cd "%t/d=1"
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -DV=1 --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib} -shared m.o -o libm%pluginext
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file="%t/d=1/m.pcm" -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path="%t/d=1/cache" -fsyntax-only main.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=FAIL
// RUN: head -n 1 cache/failed/* | tr '\t' '\n' | grep -Fx "%t/d=1/m.pcm"
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -DV=2 --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib} -shared m.o -o libm%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file="%t/d=1/m.pcm" -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path="%t/d=1/cache" -fsyntax-only -Xclang -verify main.cpp
