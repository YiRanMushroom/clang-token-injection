// recon/spec/behavior.md 4.1 and 4.3: a consteval function decorated with
// native_consteval_as runs the native function of the same name, found in a
// translation unit the compiler generates: it imports the module files of
// -fnative-module-file= and is linked with the libraries of
// -fnative-macro-lib=. What is generated is kept in -fnative-cache-path=.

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
// The second compilation finds everything in the cache. (One library more
// than the calls: the exception of the call that throws is caught by a unit that
// names its type.)
// RUN: ls %t/cache/lib | count 7
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=geo.pcm -fnative-macro-lib=./libgeo%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
// RUN: ls %t/cache/lib | count 7

//--- geo.hpp
#include <meta>
#include <string>
#include <vector>

namespace geo {
struct point { double x, y; };
struct shape { std::string name; std::vector<point> pts; };
} // namespace geo

template <> struct std::meta::wire<geo::point> {
  static constexpr wire_data to(const geo::point &p) {
    return wire_data::list({wire<double>::to(p.x), wire<double>::to(p.y)});
  }
  static constexpr geo::point from(const wire_data &d) {
    return {wire<double>::from(d[0]), wire<double>::from(d[1])};
  }
};
template <> struct std::meta::wire<geo::shape> {
  static constexpr wire_data to(const geo::shape &s) {
    return wire_data::list({wire<std::string>::to(s.name),
                            wire<std::vector<geo::point>>::to(s.pts)});
  }
  static constexpr geo::shape from(const wire_data &d) {
    return {wire<std::string>::from(d[0]),
            wire<std::vector<geo::point>>::from(d[1])};
  }
};

//--- geo.cppm
module;
#include "geo.hpp"
#include <stdexcept>
export module geo;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

int calls = 0;

export namespace geo {
using geo::point;
using geo::shape;

@impl double area(shape s) {
  // The shoelace formula: native code, run by the compiler.
  double a = 0;
  for (size_t i = 0, n = s.pts.size(); i != n; ++i) {
    const point &p = s.pts[i], &q = s.pts[(i + 1) % n];
    a += p.x * q.y - q.x * p.y;
  }
  return a < 0 ? -a / 2 : a / 2;
}

@impl shape scale(shape s, double f) {
  for (point &p : s.pts)
    p = {p.x * f, p.y * f};
  s.name += " scaled";
  return s;
}

@impl int count() { return ++calls; }
@impl void reset() { calls = 0; }
@impl std::string greet(std::string who, int n) {
  std::string r;
  for (int i = 0; i < n; ++i)
    r += "hello " + who + "; ";
  return r;
}
@impl int twice(int x) { return 2 * x; }
@impl int fails(int) { throw std::runtime_error("no"); }

int not_native(int x) { return x; }
} // namespace geo

//--- main.cpp
#include "geo.hpp"

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace geo {
@nc consteval double area(shape);
@nc consteval shape scale(shape, double);
@nc consteval int count();
@nc consteval void reset();
@nc consteval std::string greet(std::string who, int n);
@nc consteval int fails(int);
@nc consteval long twice(int);
@nc consteval int not_native(int);
@nc consteval int missing(int);
} // namespace geo

consteval geo::shape tri() { return {"tri", {{0, 0}, {4, 0}, {0, 3}}}; }
static_assert(geo::area(tri()) == 6.0);
static_assert(geo::area(geo::scale(tri(), 2)) == 24.0);
static_assert(geo::scale(tri(), 2).name == "tri scaled");
static_assert(geo::greet("you", 2) == "hello you; hello you; ");

// Every evaluation of a call runs the native function again.
consteval { geo::reset(); }
static_assert(geo::count() == 1);
static_assert(geo::count() == 2);

static_assert(geo::fails(1)); // expected-error {{not an integral constant expression}} \
  // expected-error {{an exception that cannot cross left the native function 'geo::fails'}} \
  // expected-note 0+ {{in call}}

// The same name, another type: the native code lists what it has.
static_assert(geo::twice(1) == 2); // expected-error {{not an integral constant expression}} \
  // expected-error {{does not compile}} \
  // expected-note-re {{has no function 'geo::twice' of type 'long (int)'{{(.|[[:space:]])*}}it has 'geo::twice' of type 'int (int)'}} \
  // expected-note 0+ {{in call}}

// Only functions decorated with native_consteval_implementation_as count.
static_assert(geo::not_native(1) == 1); // expected-error {{not an integral constant expression}} \
  // expected-error {{does not compile}} \
  // expected-note {{the native code has no function known as 'geo::not_native'}} expected-note 0+ {{in call}}
static_assert(geo::missing(1) == 1); // expected-error {{not an integral constant expression}} \
  // expected-error {{does not compile}} \
  // expected-note {{the native code has no function known as 'geo::missing'}} expected-note 0+ {{in call}}

// A native call that fails: "the native call of 'f' failed", with the error.
// expected-note@*:* 0+ {{}}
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
// RUN: ls %t/cache/lib | count 7
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=geo.pcm -fnative-macro-lib=./libgeo%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
// RUN: ls %t/cache/lib | count 7
