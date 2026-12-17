// recon/spec/behavior.md 4.2 (Names) and 4.3 (Templates): a class decorated
// with @wire(name) is known under that name in the native code, also as a
// template type argument of a native call; on a class template the name is
// an alias template and each specialization is known under it.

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
#include <type_traits>
export module geo;
using namespace std::meta;

export namespace geo {
@wire struct point { double x, y; };
@wire template <class T> struct tagged { T value; int tag; };
} // namespace geo

export namespace q {
// Which type the native code was given.
@native_consteval_implementation template <class T> int kind() {
  if constexpr (std::is_same_v<T, geo::point>)
    return 1;
  else if constexpr (std::is_same_v<T, geo::tagged<int>>)
    return 2;
  else
    return 0;
}
@native_consteval_implementation template <class T> double sum(T t) { return t.x + t.y; }
@native_consteval_implementation template <class T> int tag_of(T t) { return t.tag * 10 + int(t.value); }
} // namespace q

//--- main.cpp
// expected-no-diagnostics
#include <meta>
using namespace std::meta;

namespace app {
@wire(geo::point) struct pt { double x, y; };
@wire(geo::tagged) template <class T> struct tg { T value; int tag; };
} // namespace app

namespace q {
@native_consteval template <class T> consteval int kind();
@native_consteval template <class T> consteval double sum(T t);
@native_consteval template <class T> consteval int tag_of(T t);
} // namespace q

static_assert(q::kind<app::pt>() == 1);
static_assert(q::kind<geo::point>() == 1);
static_assert(q::kind<app::tg<int>>() == 2);
static_assert(q::sum(app::pt{1.5, 2.5}) == 4.0);
static_assert(q::tag_of(app::tg<int>{3, 4}) == 43);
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
