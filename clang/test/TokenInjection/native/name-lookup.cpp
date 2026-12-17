// recon/spec/behavior.md 4.3, Matching: the native function is found by
// ordinary name lookup in the native code: names reached through an inline
// namespace, a using-declaration or a namespace alias count.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile geo.cppm -o geo.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c geo.pcm -o geo.o
// RUN: %clangxx %{cxx-stdlib} -shared geo.o -o libgeo%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=geo.pcm -fnative-macro-lib=./libgeo%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp

//--- geo.cppm
module;
#include <meta>
export module geo;
using namespace std::meta;

export namespace impl {
  @native_consteval_implementation int b(int x) { return x + 2; }
}
export namespace geo {
  // geo::a is found through the inline namespace.
  inline namespace v1 {
    @native_consteval_implementation int a(int x) { return x + 1; }
  }
  // geo::b is found through the using-declaration.
  using impl::b;
  @native_consteval_implementation int c(int x) { return x + 3; }
}
// g2::c is found through the namespace alias.
export namespace g2 = geo;

//--- main.cpp
// expected-no-diagnostics
#include <meta>
using namespace std::meta;

namespace geo {
  @native_consteval consteval int a(int);
  @native_consteval consteval int b(int);
}
namespace app {
  @native_consteval(g2::c) consteval int c(int);
}
static_assert(geo::a(1) == 2);
static_assert(geo::b(1) == 3);
static_assert(app::c(1) == 4);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile geo.cppm -o geo.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c geo.pcm -o geo.o
// RUN: %clangxx %{cxx-stdlib} -shared geo.o -o libgeo%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=geo.pcm -fnative-macro-lib=./libgeo%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
