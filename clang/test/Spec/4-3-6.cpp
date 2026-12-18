// recon/spec/behavior.md 4.3, example 6: only functions and function
// templates at namespace scope; member functions are not supported.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;
// expected-note@*:* 0+ {{}}
struct shape {
  double w, h;
  @native_consteval consteval double area(this shape self);          // expected-error {{decorator 'native_consteval' cannot be applied to a member function}}
};
template <> struct std::meta::wire<shape> {
  static constexpr wire_data to(const shape &s) { return wire_data::list({wire_data(s.w), wire_data(s.h)}); }
  static constexpr shape from(const wire_data &d) { return {d[0].as<double>(), d[1].as<double>()}; }
};
@native_consteval consteval double area(shape);                      // write it like this
