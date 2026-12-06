// recon/spec/behavior.md 4.2, 4.3: the macros written after '@'
// (std::meta::wire, std::meta::native_consteval,
// std::meta::native_consteval_implementation) and gtl::implement_wire<T>!().

// REQUIRES: system-linux, cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile geo.cppm -o geo.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c geo.pcm -o geo.o
// RUN: %clang %{cxx-stdlib} -shared geo.o -o libgeo.so
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=geo.pcm -fnative-macro-lib=./libgeo.so \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note errors.cpp

//--- geo.hpp
// Seen by both sides: the program and the native code.
#include <meta>
#include <string>
#include <vector>
#include <gtl/wire>
using namespace std::meta;

namespace geo {
  @wire struct point { double x, y; };          // wire<point>: two doubles
  @wire struct shape {                          // a string and a list of points
    std::string name;
    std::vector<point> pts;
  };
}
namespace third { struct vec3 { int a, b, c; }; }
gtl::implement_wire<third::vec3>!();

//--- geo.cppm
module;
#include "geo.hpp"
export module geo;

export namespace third { using third::vec3; }
export namespace geo {
  using geo::point;
  using geo::shape;
  @native_consteval_implementation double area(shape s) {
    double a = 0;
    for (std::size_t i = 0; i < s.pts.size(); ++i) {
      const point &p = s.pts[i], &q = s.pts[(i + 1) % s.pts.size()];
      a += p.x * q.y - q.x * p.y;
    }
    return a < 0 ? -a / 2 : a / 2;
  }
  @native_consteval_implementation int sum3(third::vec3 v) { return v.a + v.b + v.c; }
}

export namespace fast {
  @native_consteval_implementation(geo::perimeter_x)   // known as geo::perimeter_x
  double px(geo::shape s) { double r = 0; for (auto &p : s.pts) r += p.x; return r; }
}

//--- main.cpp
// expected-no-diagnostics
#include "geo.hpp"
using namespace std::meta;

namespace geo {
  @native_consteval consteval double area(shape);
  @native_consteval consteval int sum3(third::vec3);
}
namespace app {
  @native_consteval(geo::perimeter_x) consteval double px(geo::shape);
  @wire(geo::pt2) struct pt { double x, y; };     // also declares geo::pt2 = app::pt
}
static_assert(std::is_same_v<geo::pt2, app::pt>);
static_assert(wire<app::pt>::from(wire<app::pt>::to({1, 2})).y == 2);
static_assert(wire<third::vec3>::from(wire<third::vec3>::to({1, 2, 3})).c == 3);

consteval geo::shape tri() { return {"tri", {{0, 0}, {4, 0}, {0, 3}}}; }
static_assert(geo::area(tri()) == 6.0);          // runs the native geo::area
static_assert(app::px(tri()) == 4.0);            // runs fast::px
static_assert(geo::sum3({1, 2, 3}) == 6);

//--- errors.cpp
#include <meta>
#include <gtl/wire>
using namespace std::meta;
using namespace std::meta;

namespace geo {
  @wire struct handle { void* p; };             // expected-error {{}}
}
namespace third { class secret { int key; public: int k() const { return key; } }; }
gtl::implement_wire<third::secret>!();          // expected-error {{}}

struct twice { int v; };
template <> struct std::meta::wire<twice> {
  static constexpr wire_data to(const twice &t) { return wire_data(t.v); }
  static constexpr twice from(const wire_data &d) { return {d.as<int>()}; }
};
gtl::implement_wire<twice>!();                  // expected-error {{}}
