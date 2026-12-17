// recon/spec/behavior.md 4.4: the code the compiler generates for a native
// call is built once, into the cache: a second compile of the same program
// finds it there and compiles nothing (the time trace has no NativeCompile).
// Once, each generated unit was compiled with the precompiled header of what
// it includes, which it repeated, and failed; it was compiled again without
// it every time.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile ct.cppm -o ct.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c ct.pcm -o ct.o
// RUN: %clangxx %{cxx-stdlib} -shared ct.o -o libct%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=ct.pcm \
// RUN:   -fnative-macro-lib=./libct%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -ftime-trace=%t/first.json \
// RUN:   -Xclang -ftime-trace-granularity=0 main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=ct.pcm \
// RUN:   -fnative-macro-lib=./libct%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -ftime-trace=%t/second.json \
// RUN:   -Xclang -ftime-trace-granularity=0 main.cpp
// RUN: FileCheck %s --check-prefix=FIRST < %t/first.json
// RUN: FileCheck %s --check-prefix=SECOND < %t/second.json
// The first compile builds the generated units once, with the precompiled
// header; the second builds nothing.
// FIRST:      "name":"NativeCompile"
// FIRST-NOT:  "name":"NativeCompile"
// SECOND-NOT: "name":"NativeCompile"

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
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=ct.pcm \
// RUN:   -fnative-macro-lib=./libct%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -ftime-trace=%t/first.json \
// RUN:   -Xclang -ftime-trace-granularity=0 main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=ct.pcm \
// RUN:   -fnative-macro-lib=./libct%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -ftime-trace=%t/second.json \
// RUN:   -Xclang -ftime-trace-granularity=0 main.cpp
// RUN: FileCheck %s --check-prefix=FIRST < %t/first.json
// RUN: FileCheck %s --check-prefix=SECOND < %t/second.json
