// recon/spec/behavior.md 4.2, example 5: @wire on a class writes wire<T>
// after the class, element by element.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
#include <string>
#include <vector>
using namespace std::meta;
// expected-note@*:* 0+ {{}}
template <class T> concept defined = requires { sizeof(T); };

namespace geo {
  @wire struct point { double x, y; };          // defines wire<point>: two doubles

  @wire struct shape {                          // defines wire<shape>: a string and a list of points
    std::string name;
    std::vector<point> pts;
  };

  @wire struct handle { void* p; };             // expected-error {{std::meta::wire<void *> is not defined (element p of 'geo::handle')}}

  @wire template <class T> struct tagged { T value; int tag; };
  // nothing yet; wire<tagged<int>> is defined when tagged<int> is first formed (on_substitution, 12.3)
}

consteval bool check() {
  wire_data p = wire<geo::point>::to({1, 2});
  wire_data s = wire<geo::shape>::to({"tri", {{0, 0}, {4, 0}, {0, 3}}});
  geo::shape back = wire<geo::shape>::from(s);
  geo::tagged<int> t{7, 1};
  wire_data w = wire<geo::tagged<int>>::to(t);
  return p.size() == 2 && p[0].as<double>() == 1 && p[1].as<double>() == 2 &&
         s.size() == 2 && s[0].as<std::string>() == "tri" && s[1].size() == 3 && s[1][1][0].as<double>() == 4 &&
         back.name == "tri" && back.pts.size() == 3 && back.pts[2].y == 3 &&
         w.size() == 2 && w[0].as<int>() == 7 && wire<geo::tagged<int>>::from(w).tag == 1;
}
static_assert(check());
using formed = geo::tagged<long>;                 // formed here
static_assert(defined<wire<geo::tagged<long>>>);
