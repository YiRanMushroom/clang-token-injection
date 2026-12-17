// recon/spec/behavior.md 4.2: wire_as, the metafunction of @wire and
// gtl::implement_wire: wire<T> written after the class, which is taken apart
// like a structured binding.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
#include <string>
#include <vector>

using namespace std::meta;

consteval decorator_result w(info c) { return wire_as(c, ""); }
consteval decorator_result w_geo_point(info c) { return wire_as(c, "lib::point"); }

template <class T> constexpr bool round_trip(const T &v) {
  return wire<T>::from(wire<T>::to(v)) == v;
}

namespace geo {
@w struct point {
  double x, y;
  bool operator==(const point &) const = default;
};
@w struct shape {
  std::string name;
  std::vector<point> pts;
  bool operator==(const shape &) const = default;
};
} // namespace geo

static_assert(round_trip(geo::point{1, 2}));
static_assert(round_trip(geo::shape{"tri", {{0, 0}, {4, 0}, {0, 3}}}));
static_assert(wire<geo::point>::to({1, 2}).size() == 2);
static_assert(wire<geo::point>::to({1, 2})[1].as<double>() == 2);

namespace app {
@w_geo_point struct pt {
  double x, y;
  bool operator==(const pt &) const = default;
};
} // namespace app
static_assert(std::is_same_v<lib::point, app::pt>);
static_assert(round_trip(app::pt{3, 4}));

@w struct handle { void *p; }; // expected-error@15 {{std::meta::wire<void *> is not defined (element p of 'handle')}}

@w class secret { int key; }; // expected-error@15 {{member 'key' of 'secret' is not public}}

@w struct twice { int v; };
template <> struct std::meta::wire<twice> {}; // expected-error {{redefinition}}

// The reason a decorator fails is given where the metafunction is called.
// expected-note@*:* 0+ {{}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s
