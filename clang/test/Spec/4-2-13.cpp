// recon/spec/behavior.md 4.2, example 13: @wire is a library macro that
// expands to a use of the metafunction wire_as, which can be used directly.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <string_view>
#include <type_traits>
using namespace std::meta;


// The metafunction is the function the synopsis declares.
static_assert(is_function(^^std::meta::wire_as) &&
              type_of(^^std::meta::wire_as) == ^^decorator_result(info, std::string_view));
consteval decorator_result my_wire(info c) { return std::meta::wire_as(c, "geo::point"); }   // forwarding

@my_wire struct pt { double x, y; };
static_assert(std::is_same_v<geo::point, pt>);
consteval bool check() { return wire<pt>::to({1, 2}).size() == 2; }
static_assert(check());
