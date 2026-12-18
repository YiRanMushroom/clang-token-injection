// recon/spec/behavior.md 4.2, 4.3: what crosses, exactly.
// - a long double crosses exactly: infinities, NaN, the largest and the
//   denormal values, the sign of zero;
// - @wire takes a class apart like a structured binding (the members may be
//   in a base) and follows a class made of itself (std::vector<node>);
// - @wire(name) on a class template: the native name of a specialization
//   spells its type arguments by their native names;
// - an exception crosses if its type does, also when the program had not
//   used its wire<T> (an enum, a std::vector);
// - a native-side name without a namespace in an exported namespace;
// - a template whose pack is followed by a deduced parameter;
// - a partition of a native module is not imported, its file is given.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile part.cppm -o nat-part.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fmodule-file=nat:part=nat-part.pcm --precompile nat.cppm -o nat.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c nat-part.pcm -o nat-part.o
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fmodule-file=nat:part=nat-part.pcm -fPIC -c nat.pcm -o nat.o
// RUN: %clangxx %{cxx-stdlib} -shared nat.o nat-part.o -o libnat%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=nat.pcm -fnative-module-file=nat-part.pcm \
// RUN:   -fnative-macro-lib=./libnat%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=nat.pcm -fnative-module-file=nat-part.pcm \
// RUN:   -fnative-macro-lib=./libnat%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify \
// RUN:   -Xclang -verify-ignore-unexpected=note errors.cpp

//--- part.cppm
module;
#include <meta>
export module nat:part;
export namespace geo {
@std::meta::native_consteval_implementation int inpart(int x) { return x * 3; }
}

//--- nat.cppm
module;
#include <meta>
#include <cmath>
#include <limits>
#include <string>
#include <vector>
export module nat;
export import :part;
using namespace std::meta;
export namespace geo {
enum class color { red, green };
@wire struct point { double x, y; };
@wire template <class T> struct tagged { T value; int tag; };
struct B { int x; };
@wire struct D : B {};
@wire struct node { int v; std::vector<node> kids; };

@native_consteval_implementation long double ld(long double v) { return v; }
@native_consteval_implementation double d(double v) { return v; }
@native_consteval_implementation bool neg(long double v) { return std::signbit(v); }

@native_consteval_implementation template <class T> int kind() {
  if constexpr (std::is_same_v<T, tagged<point>>) return 1;
  else if constexpr (std::is_same_v<T, tagged<tagged<point>>>) return 2;
  else return 0;
}
@native_consteval_implementation int dx(D d) { return d.x; }
@native_consteval_implementation int count(node n) {
  int c = 1;
  for (const node &k : n.kids)
    c += count(k);
  return c;
}
@native_consteval_implementation node tree() { return {1, {{2, {}}, {3, {{4, {}}}}}}; }

@native_consteval_implementation int t_enum(int) { throw color::green; }
@native_consteval_implementation int t_vec(int) { throw std::vector<int>{1, 2}; }
@native_consteval_implementation int t_double(int) { throw 2.5; }

@native_consteval_implementation(area) int area_impl(int s) { return s * s; }

@native_consteval_implementation template <class... Ts, class U>
int mixed(U u, Ts... ts) { return sizeof...(Ts) * 100 + int(u); }
}

//--- common.hpp
#pragma once
#include <limits>
#include <meta>
#include <string>
#include <vector>
using namespace std::meta;
namespace geo { enum class color { red, green }; }

//--- main.cpp
// expected-no-diagnostics
#include "common.hpp"
namespace app {
@wire(geo::point) struct pt { double x, y; };
@wire(geo::tagged) template <class T> struct tg { T value; int tag; };
}
namespace geo {
struct B { int x; };
@wire struct D : B {};
@wire struct node { int v; std::vector<node> kids; };
@native_consteval consteval long double ld(long double);
@native_consteval consteval double d(double);
@native_consteval consteval bool neg(long double);
@native_consteval template <class T> consteval int kind();
@native_consteval consteval int dx(D);
@native_consteval consteval int count(node);
@native_consteval consteval node tree();
@native_consteval consteval int t_enum(int);
@native_consteval consteval int t_vec(int);
@native_consteval consteval int t_double(int);
@native_consteval consteval int inpart(int);
@native_consteval template <class... Ts, class U> consteval int mixed(U u, Ts... ts);
}
@native_consteval consteval int area(int);

using LD = std::numeric_limits<long double>;
using DL = std::numeric_limits<double>;
static_assert(geo::ld(LD::max()) == LD::max());
static_assert(geo::ld(-LD::max()) == -LD::max());
static_assert(geo::ld(LD::denorm_min()) == LD::denorm_min());
static_assert(geo::ld(LD::min()) == LD::min());
static_assert(geo::ld(1.0L / 3) == 1.0L / 3);
static_assert(geo::ld(LD::infinity()) == LD::infinity());
static_assert(geo::ld(-LD::infinity()) == -LD::infinity());
static_assert(geo::ld(LD::quiet_NaN()) != geo::ld(LD::quiet_NaN()));
static_assert(geo::d(DL::infinity()) == DL::infinity());
static_assert(geo::d(DL::denorm_min()) == DL::denorm_min());
static_assert(geo::neg(-0.0L) && !geo::neg(0.0L));

static_assert(geo::kind<app::tg<app::pt>>() == 1);
static_assert(geo::kind<app::tg<app::tg<app::pt>>>() == 2);
static_assert(geo::dx(geo::D{{9}}) == 9);
static_assert(geo::count({1, {{2, {}}, {3, {}}}}) == 3);
static_assert(geo::tree().kids[1].kids[0].v == 4);

consteval int c_enum() { try { return geo::t_enum(0); } catch (geo::color c) { return int(c); } }
consteval int c_vec() { try { return geo::t_vec(0); } catch (const std::vector<int> &v) { return v[1]; } }
consteval double c_double() { try { return geo::t_double(0); } catch (double x) { return x; } }
static_assert(c_enum() == 1);
static_assert(c_vec() == 2);
static_assert(c_double() == 2.5);

static_assert(area(3) == 9);
static_assert(geo::mixed(5, 1, 2.0) == 205);
static_assert(geo::mixed(7) == 7);
static_assert(geo::inpart(3) == 9);

//--- errors.cpp
#include "common.hpp"
struct onlyto { int v; };
template <> struct std::meta::wire<onlyto> {
  static constexpr wire_data to(const onlyto &o) { return wire_data(o.v); }
};
struct B1 { int a; };
struct B2 { int b; };
@wire struct two : B1, B2 {}; // expected-error {{cannot define 'std::meta::wire<two>'}} expected-note {{'B1' and 'B2' both have non-static data members}}
struct PB { int a; };
@wire struct hidden : protected PB {}; // expected-error {{cannot define 'std::meta::wire<hidden>'}} expected-note {{'PB' is not a public base class of 'hidden'}}
namespace geo {
@native_consteval consteval int ot(onlyto); // expected-error {{cannot pass argument of type 'onlyto' to native function 'geo::ot'}} expected-note {{'std::meta::wire<onlyto>' has no member 'from' and 'std::meta::translate_wire<onlyto>' is an incomplete type}}
}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile part.cppm -o nat-part.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fmodule-file=nat:part=nat-part.pcm --precompile nat.cppm -o nat.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c nat-part.pcm -o nat-part.o
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fmodule-file=nat:part=nat-part.pcm -fPIC -c nat.pcm -o nat.o
// RUN: %clangxx %{cxx-stdlib} -shared nat.o nat-part.o -o libnat%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=nat.pcm -fnative-module-file=nat-part.pcm \
// RUN:   -fnative-macro-lib=./libnat%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=nat.pcm -fnative-module-file=nat-part.pcm \
// RUN:   -fnative-macro-lib=./libnat%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify \
// RUN:   -Xclang -verify-ignore-unexpected=note errors.cpp
