// recon/spec/behavior.md 4.2, example 7: @wire and implement_wire with a
// qualified name: the name this class is known under, declared as an alias.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <gtl/wire>
#include <type_traits>
using namespace std::meta;
namespace third { struct vec3 { float x, y, z; }; }

namespace app {
  @wire(geo::point) struct pt { double x, y; };     // also declares:  namespace geo { using point = app::pt; }
}
gtl::implement_wire<third::vec3>!(geo::vec3);       // the same for a class that cannot be changed

static_assert(std::is_same_v<geo::point, app::pt>);
static_assert(std::is_same_v<geo::vec3, third::vec3>);
static_assert(is_type_alias(^^geo::point) && is_type_alias(^^geo::vec3));
consteval bool check() {
  return wire<app::pt>::to({1, 2}).size() == 2 && wire<third::vec3>::to({1, 2, 3}).size() == 3;
}
static_assert(check());
