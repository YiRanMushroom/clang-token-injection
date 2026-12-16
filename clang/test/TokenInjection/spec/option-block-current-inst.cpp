// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify=expected,def -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify=expected,perm -Xclang -verify-ignore-unexpected=note %s

// Spec 3a.1, 3a.2: a consteval block of a class template may add members to
// each specialization, so a member of the current instantiation that the
// template does not declare (this->m, V::m) is looked up at the
// instantiation, also with the option, where the member list is kept and
// read for each specialization.
#include <meta>
#include <type_traits>
template <class T> struct V {
  consteval { if (std::meta::is_floating_point_type(^^T)) queue_injection(^^{ int near(int) const { return 1; } }); }
  int viaThis() const { if constexpr (std::is_floating_point_v<T>) return this->near(0); else return 0; }
  int viaClass() const { if constexpr (std::is_floating_point_v<T>) return V::near(0); else return 0; }
  int unused() const { return this->missing; }
};
int a = V<int>{}.viaThis() + V<int>{}.viaClass();
int b = V<double>{}.viaThis() + V<double>{}.viaClass();
// Without a block, as in C++.
template <class T> struct W {
  int unused() const { return this->missing; } // expected-error {{no member named 'missing' in 'W<T>'}}
};

// By default, named without this->, a member a block adds is not found, as a
// member of a dependent base is not; with the option the member list is read
// for each specialization in order, and the block comes first.
template <class T> struct U {
  consteval { queue_injection(^^{ int near(const U &) const { return 1; } }); }
  int same(const U &o) const { return near(o); } // def-error {{explicit qualification required to use member 'near': a consteval block of the class template adds it, so it is named as a member of a dependent base (write 'this->')}}
};
int c = U<int>{}.same(U<int>{});
