// recon/spec/behavior.md 4.2, example 6: gtl::implement_wire<T>!() for a
// class that cannot be changed.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
#include <gtl/wire>
using namespace std::meta;
// expected-note@*:* 0+ {{}}
namespace third {
struct vec3 { float x, y, z; };
class secret { int key; public: int shown; };
}

gtl::implement_wire<third::vec3>!();      // at namespace scope: defines wire<third::vec3>
gtl::implement_wire<third::secret>!();    // expected-error {{member 'key' of 'third::secret' is not public; write std::meta::wire<third::secret> by hand}}

consteval bool check() {
  wire_data d = wire<third::vec3>::to({1, 2, 3});
  return d.size() == 3 && wire<third::vec3>::from(d).z == 3;
}
static_assert(check());
