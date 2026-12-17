// A -fnative-macro-lib= library is loaded from a copy in the cache, in a
// directory named by the hash of its content, under its own file name: no
// process holds the file the build writes (Windows locks a loaded DLL), and
// a rebuilt library is a new copy, which a later compilation loads.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -DV=1 --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib} -shared m.o -o libm%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=m.pcm -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify -DV=1 main.cpp
// RUN: ls %t/cache/load | count 1
// RUN: ls %t/cache/load/*/libm%pluginext
// The library is rebuilt: a second copy, and its new code is run.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -DV=2 --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib} -shared m.o -o libm%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=m.pcm \
// RUN:   -fnative-macro-lib=./libm%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify -DV=2 main.cpp
// RUN: ls %t/cache/load | count 2

//--- m.cppm
module;
#include <meta>
export module m;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

export namespace m {
@impl int f() { return V; }
} // namespace m

//--- main.cpp
// expected-no-diagnostics
#include <meta>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace m {
@nc consteval int f();
} // namespace m

static_assert(m::f() == V);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -DV=1 --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib} -shared m.o -o libm%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=m.pcm -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify -DV=1 main.cpp
// RUN: ls %t/cache/load | count 1
// RUN: ls %t/cache/load/*/libm%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -DV=2 --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib} -shared m.o -o libm%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=m.pcm \
// RUN:   -fnative-macro-lib=./libm%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify -DV=2 main.cpp
// RUN: ls %t/cache/load | count 2
