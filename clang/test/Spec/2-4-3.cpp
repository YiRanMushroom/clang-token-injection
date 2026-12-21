// recon/spec/behavior.md 3a.1 (with -fexperimental-macro-support, where a block of a template runs at each instantiation): unqualified names in injected tokens do not find
// members of a base that depends on a template parameter, as written by hand; this-> does.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

template <class T> struct B { int base_v = 1; };
template <class T>
struct D : B<T> {
  consteval { queue_injection(^^{ int get() { return base_v; } }); }        // expected-error {{explicit qualification required to use member 'base_v' from dependent base class}}
  consteval { queue_injection(^^{ int get2() { return this->base_v; } }); } // OK, as written by hand
};
int x = D<int>{}.get2();
int y = D<int>{}.get();
