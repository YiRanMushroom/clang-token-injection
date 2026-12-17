// recon/spec/behavior.md 4.3, Templates: every template argument is passed
// along: a type or a template is looked up by its name in the native code, a
// value is sent like a function argument (its type must cross). A name
// argument works on function templates on either side.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile tm.cppm -o tm.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c tm.pcm -o tm.o
// RUN: %clangxx %{cxx-stdlib} -shared tm.o -o libtm%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=tm.pcm -fnative-macro-lib=./libtm%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp

//--- tm.cppm
module;
#include <meta>
#include <vector>
#include <list>
#include <type_traits>
export module tm;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}
consteval std::meta::decorator_result as_scale(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "geo::scale");
}

export namespace tq {
enum class color { red, green, blue };
struct pt { double x, y; };
} // namespace tq

template <> struct std::meta::wire<tq::pt> {
  static constexpr wire_data to(const tq::pt &p) {
    return wire_data::list({wire<double>::to(p.x), wire<double>::to(p.y)});
  }
  static constexpr tq::pt from(const wire_data &d) {
    return {wire<double>::from(d[0]), wire<double>::from(d[1])};
  }
};

export namespace tq {
@impl template <double F> double times(double v) { return v * F; }
@impl template <color C> int code() { return int(C) * 10; }
@impl template <pt P> double dot(pt q) { return P.x * q.x + P.y * q.y; }
@impl template <int... Ns> int sum() { return (0 + ... + Ns); }
@impl template <template <class...> class C> int count(int n) {
  C<int> c;
  for (int i = 0; i < n; ++i)
    c.push_back(i);
  return int(c.size()) * (std::is_same_v<C<int>, std::vector<int>> ? 1 : -1);
}
@impl template <class T, int N> T scaled_impl(T v) { return v * N; }
// Known as geo::scale (and declares it).
@as_scale template <class T, int N> T scale_impl(T v) { return v * N; }
@impl template <const int &R> int deref() { return R; }
@impl template <class T> int sz() { return int(sizeof(T)); }
} // namespace tq

//--- main.cpp
#include <meta>
#include <vector>
#include <list>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}
consteval std::meta::decorator_result nc_scale(std::meta::info f) {
  return std::meta::native_consteval_as(f, "geo::scale");
}

namespace tq {
enum class color { red, green, blue };
struct pt { double x, y; };
} // namespace tq

template <> struct std::meta::wire<tq::pt> {
  static constexpr wire_data to(const tq::pt &p) {
    return wire_data::list({wire<double>::to(p.x), wire<double>::to(p.y)});
  }
  static constexpr tq::pt from(const wire_data &d) {
    return {wire<double>::from(d[0]), wire<double>::from(d[1])};
  }
};

namespace tq {
@nc template <double F> consteval double times(double v);
@nc template <color C> consteval int code();
@nc template <pt P> consteval double dot(pt q);
@nc template <int... Ns> consteval int sum();
@nc template <template <class...> class C> consteval int count(int n);
@nc template <const int &R> consteval int deref();
@nc template <class T> consteval int sz();
} // namespace tq

// A type the native code does not have.
namespace app {
struct only_here { int v; };
} // namespace app
template <> struct std::meta::wire<app::only_here> {
  static constexpr wire_data to(const app::only_here &o) { return wire_data(o.v); }
  static constexpr app::only_here from(const wire_data &d) { return {d.as<int>()}; }
};

namespace app {
// Calling app::sc runs tq::scale_impl; geo::scale is declared here too.
@nc_scale template <class T, int N> consteval T sc(T v);
} // namespace app

static_assert(tq::times<2.5>(4.0) == 10.0);
static_assert(tq::code<tq::color::blue>() == 20);
static_assert(tq::dot<tq::pt{1.0, 2.0}>({3.0, 4.0}) == 11.0);
static_assert(tq::sum<1, 2, 3>() == 6);
static_assert(tq::sum<>() == 0);
static_assert(tq::count<std::vector>(3) == 3);
static_assert(tq::count<std::list>(2) == -2);
static_assert(app::sc<int, 3>(5) == 15);
static_assert(geo::scale<double, 2>(1.5) == 3.0);
static_assert(tq::sz<tq::pt>() == 16);
static_assert(tq::sz<app::only_here>() == 4); // expected-error {{not an integral constant expression}} \
  // expected-error {{the native code has no type '::app::only_here' (a template argument of 'tq::sz')}}

constexpr int k = 4;
static_assert(tq::deref<k>() == 4); // expected-error {{not an integral constant expression}} \
  // expected-error {{a template argument of type 'const int &' cannot be sent: a pointer or a reference arrives as its translate_wire type, which the native template's parameter of type 'const int &' cannot take}}

// expected-note@*:* 0+ {{}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile tm.cppm -o tm.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c tm.pcm -o tm.o
// RUN: %clangxx %{cxx-stdlib} -shared tm.o -o libtm%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=tm.pcm -fnative-macro-lib=./libtm%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
