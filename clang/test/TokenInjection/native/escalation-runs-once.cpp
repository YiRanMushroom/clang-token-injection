// recon/spec/behavior.md 4.3: every evaluation of a call runs the native
// function once. Whether an immediate invocation in a function that may
// escalate (6a, P2564) is a constant expression is only tried: that runs no
// native call, so the call runs once, when the function is evaluated.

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
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=ct.pcm \
// RUN:   -fnative-macro-lib=./libct%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp

//--- ct.cppm
module;
#include <meta>
#include <vector>
export module ct;
consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}
// Each call returns how many times it has run.
export namespace ct {
@impl int next() { static int n = 0; return ++n; }
@impl std::vector<int> nextv() { static int n = 100; return {++n}; }
}

//--- main.cpp
// expected-no-diagnostics
#include <meta>
#include <vector>
consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}
namespace ct {
@nc consteval int next();
@nc consteval std::vector<int> nextv();
}

constexpr int a = ct::next();
constexpr int b = ct::next();
constexpr int c = [] { return ct::next(); }();
static_assert(a == 1 && b == 2 && c == 3);
constexpr int d = ct::nextv()[0];
// The vector is not a constant result: the lambda escalates.
constexpr int e = [] { return ct::nextv()[0]; }();
static_assert(d == 101 && e == 102);
// Each evaluation of the escalated function runs the call once.
constexpr auto l = [] { return ct::nextv()[0]; };
constexpr int f = l();
constexpr int g = l();
static_assert(f == 103 && g == 104);
// A constexpr function escalates too (6a).
constexpr int h() { return ct::nextv()[0] + ct::next(); }
static_assert(h() == 105 + 4);
// A static block is run-time code (16d): a native call in it is a constant
// where it is written, run once; at namespace scope and in a function.
int sb = 0, sbl = 0;
static { sb = ct::next(); }
void blk() { static { sbl = ct::next(); } }
constexpr int i = ct::next();
static_assert(i == 7);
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
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=ct.pcm \
// RUN:   -fnative-macro-lib=./libct%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
