// recon/spec/behavior.md 4.3: each evaluation of a native call runs the
// native function once, also when an exception leaves it whose type the
// generated translation unit did not name yet (an instantiation of a partial
// wire specialization, a type that does not cross).

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile chk.cppm -o chk.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c chk.pcm -o chk.o
// RUN: %clangxx %{cxx-stdlib} -shared chk.o -o libchk%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=chk.pcm -fnative-macro-lib=./libchk%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp

//--- chk.cppm
module;
#include <meta>
#include <stdexcept>
#include <utility>
#include <vector>
export module chk;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

int Runs = 0;

export namespace chk {
@impl int runs(int) { return Runs; }
@impl int pairs(int x) {
  ++Runs;
  throw std::vector<std::pair<int, short>>{{x, short(x + 1)}};
}
@impl int fails(int) {
  ++Runs;
  throw std::runtime_error("no");
}
} // namespace chk

//--- main.cpp
#include <meta>
#include <utility>
#include <vector>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace chk {
@nc consteval int runs(int);
@nc consteval int pairs(int);
@nc consteval int fails(int);
} // namespace chk

consteval int caught(int x) {
  try {
    return chk::pairs(x);
  } catch (const std::vector<std::pair<int, short>> &v) {
    return v[0].first * 10 + v[0].second;
  }
}
static_assert(caught(4) == 45);
static_assert(chk::runs(0) == 1);
static_assert(caught(5) == 56);
static_assert(chk::runs(0) == 2);

// A type that does not cross: an error, and the function ran once.
static_assert(chk::fails(0) == 0); // expected-error {{not an integral constant expression}} \
  // expected-error {{an exception that cannot cross left the native function 'chk::fails'}}
static_assert(chk::runs(0) == 3);

// expected-note@*:* 0+ {{}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile chk.cppm -o chk.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c chk.pcm -o chk.o
// RUN: %clangxx %{cxx-stdlib} -shared chk.o -o libchk%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=chk.pcm -fnative-macro-lib=./libchk%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
