// recon/spec/behavior.md 4.2, example 8: @wire(name) on a class template
// declares an alias template with the same template parameters.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <type_traits>
using namespace std::meta;

@wire(geo::tagged) template <class T> struct tagged { T value; int tag; };
// also declares:  namespace geo { template <class T> using tagged = ::tagged<T>; }
// tagged<int> is known as geo::tagged<int>

static_assert(is_alias_template(^^geo::tagged));
static_assert(std::is_same_v<geo::tagged<int>, ::tagged<int>>);
consteval bool check() {
  wire_data d = wire<tagged<int>>::to({5, 6});
  return d.size() == 2 && wire<geo::tagged<int>>::from(d).value == 5;
}
static_assert(check());
