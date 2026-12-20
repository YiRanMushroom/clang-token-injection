// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// An entity token naming a class template is the template-name of the
// class-head of an explicit or partial specialization: injected code can
// specialize a template whose name the code it is injected into does not see.
#include <meta>

namespace lib {
template <class T> struct trait { static constexpr int v = 0; };
template <class T> struct box {};
consteval void specialize(std::meta::info T) {
  std::meta::queue_injection(^^{
    template <> struct \(^^trait)<\(T)> {
      static constexpr int v = 1;
    };
    template <class U> struct \(^^trait)<\(^^box)<U>> {
      static constexpr int v = 2;
    };
  });
}
} // namespace lib

namespace user {
struct A {};
} // namespace user
// A specialization is declared in a namespace that encloses the template's.
consteval { lib::specialize(^^user::A); }

static_assert(lib::trait<user::A>::v == 1);
static_assert(lib::trait<lib::box<int>>::v == 2);
static_assert(lib::trait<int>::v == 0);
