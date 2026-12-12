// recon/spec/behavior.md 4.2, example 4: a specialization written by hand.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
namespace geo { struct point { double x, y; }; }
namespace std::meta {
template <> struct wire<geo::point> {
  static constexpr wire_data to(const geo::point& p) {
    return wire_data::list({ wire<double>::to(p.x), wire<double>::to(p.y) });
  }
  static constexpr geo::point from(const wire_data& d) {
    return { wire<double>::from(d[0]), wire<double>::from(d[1]) };
  }
};
}
using namespace std::meta;
consteval bool round() {
  geo::point p = wire<geo::point>::from(wire<geo::point>::to({1.5, -2}));
  return p.x == 1.5 && p.y == -2;
}
static_assert(round());
