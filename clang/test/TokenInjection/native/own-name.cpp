// recon/spec/behavior.md 4.3, Matching: a name given to either decorator that
// is the function's own qualified name is the same as no name: nothing more is
// declared (no second geo::area, no redeclaration error), on both sides, for
// functions and function templates, written with or without a leading '::'.
// A leading '::' names the global namespace: '::geo::cube' and 'geo::cube' are
// one name, when matching too.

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

consteval decorator_result impl_vol(info f) {
  return native_consteval_implementation_as(f, "::geo::vol");
}

export namespace geo {
  @native_consteval_implementation(geo::area) int area(int s) { return s * s; }
  @impl_vol int vol(int s) { return s * s * s; }
  @native_consteval_implementation(geo::twice)
  template <class T> T twice(T t) { return t + t; }
  // Each name is declared once: a second declaration would make these
  // ambiguous.
  int use(int s) { return area(s) + vol(s) + twice(s); }
  @native_consteval_implementation int cube(int s) { return s * s * s; }
}
export namespace other {
  // Known as fast::sq and fast::thrice (declared here as other names).
  @native_consteval_implementation(::fast::sq) int sq_impl(int s) { return s * s; }
  @native_consteval_implementation(::fast::thrice)
  template <class T> T thrice_impl(T t) { return t + t + t; }
  int use(int s) { return fast::sq(s) + fast::thrice(s); }
}

//--- main.cpp
// expected-no-diagnostics
#include <meta>
using namespace std::meta;

consteval decorator_result nc_vol(info f) {
  return native_consteval_as(f, "::geo::vol");
}

namespace geo {
  @native_consteval(geo::area) consteval int area(int);
  @nc_vol consteval int vol(int);
  @native_consteval(geo::twice) template <class T> consteval T twice(T);
}

static_assert(geo::area(3) == 9);
static_assert(geo::vol(2) == 8);
static_assert(geo::twice(21) == 42);

namespace app {
  @native_consteval(::geo::cube) consteval int c(int);
  @native_consteval(fast::sq) consteval int sq(int);
  @native_consteval(::fast::thrice) template <class T> consteval T th(T);
}
static_assert(app::c(3) == 27);
static_assert(app::sq(7) == 49);
static_assert(app::th(4) == 12);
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
