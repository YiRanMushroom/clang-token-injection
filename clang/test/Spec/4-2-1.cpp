// recon/spec/behavior.md 4.2, example 1: wire<T> is declared and not defined;
// a specialization with to and from makes T cross.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
namespace geo { struct point { double x, y; }; }
struct other {};
template <class T> concept defined = requires { sizeof(T); };

namespace std::meta {
static_assert(!defined<wire<other>>);    // not defined: T cannot cross

template <> struct wire<geo::point> {
  static constexpr wire_data  to(const geo::point& p);      // T -> wire_data
  static constexpr geo::point from(const wire_data& d);     // wire_data -> T
};
static_assert(defined<wire<geo::point>>);
}
