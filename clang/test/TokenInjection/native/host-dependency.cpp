// recon/spec/behavior.md 4.4: native code asks the compiler from any library
// of the process, also one the compiler did not load itself: here libb, a
// dependency of the native library libgen (the only one named). The host is
// found in the executable (clang, clang-native-helper), not in the
// environment.

// REQUIRES: cxx-stdlib, cxx-stdlib-run, plugins
// UNSUPPORTED: system-windows
// RUN: rm -rf %t && split-file %s %t && cd %t && mkdir deps
// RUN: %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -shared b.cpp -o deps/libb%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile gen.cppm -o gen.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c gen.pcm -o gen.o
// RUN: %clangxx %{cxx-stdlib} -shared gen.o -Ldeps -lb -Wl,-rpath,%t/deps -o libgen%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp

// Outside the compiler (a program of its own) native code finds no host.
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   app.cpp -Ldeps -lb -Wl,-rpath,%t/deps -o app
// RUN: ./app | FileCheck %s
// CHECK: not running inside the compiler: no module of the program exports '__gcpp_native_host'

//--- b.h
#include <meta>
#include <string>
std::string b_name(std::meta::native::info);

//--- b.cpp
#include "b.h"
std::string b_name(std::meta::native::info t) {
  return "b:" + std::meta::native::identifier_of(t);
}

//--- gen.cppm
module;
#include <meta>
#include <string>
#include "b.h"
export module gen;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

export namespace gen {
@impl std::string name(std::meta::native::info t) { return b_name(t); }
} // namespace gen

//--- main.cpp
// expected-no-diagnostics
#include <meta>
#include <string>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace gen {
@nc consteval std::string name(std::meta::info);
} // namespace gen

struct Row {};
static_assert(gen::name(^^Row) == "b:Row");

//--- app.cpp
#include "b.h"
#include <cstdio>
int main() {
  try {
    b_name(std::meta::native::info{});
  } catch (const std::meta::native::exception &e) {
    std::puts(e.what());
  }
}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t && mkdir deps
// RUN: %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -shared b.cpp -o deps/libb%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile gen.cppm -o gen.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c gen.pcm -o gen.o
// RUN: %clangxx %{cxx-stdlib} -shared gen.o -Ldeps -lb -Wl,-rpath,%t/deps -o libgen%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   app.cpp -Ldeps -lb -Wl,-rpath,%t/deps -o app
// RUN: ./app | FileCheck %s
