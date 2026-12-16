// Spec 8.4, 9.1 (DECO-10): in a class template specialization, an
// access-specifier that a member decorator injects with
// queue_injection(parent_of(m), ...) applies only to the injected tokens, as
// in a class that is not a template; one that a consteval block of the class
// injects goes on to the members written after it, as in either. Both modes.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
#include <meta>
#include <cstddef>
using namespace std::meta;
consteval decorator_result twin(info m) {
  queue_injection(parent_of(m), ^^{ int \(id(identifier_of(m), "2")); });
  return keep();
}
template <class T> struct TG { @twin T a; T b; };
static_assert(offsetof(TG<int>, a) == 0 && offsetof(TG<int>, a2) == 4 && offsetof(TG<int>, b) == 8);
consteval decorator_result priv(info m) {
  queue_injection(parent_of(m), ^^{ private: int \(id(identifier_of(m), "_p")); }); // #privinj
  return keep();
}
struct H { @priv int a; int b; };
int hb = H{}.b;
template <class T> struct TH { @priv T a; T b; };
int thb = TH<int>{}.b;
int thp = TH<int>{}.a_p; // expected-error {{'a_p' is a private member of 'TH<int>'}}
                         // expected-note@* {{declared private here}}
                         // expected-note@#privinj {{in token sequence injected here}}
template <class T> struct TB {
  T a;
  consteval { queue_injection(^^{ private: int hidden; }); }
  T b;
};
int tbb = TB<int>{}.b;   // expected-error {{'b' is a private member of 'TB<int>'}}
                         // expected-note@-3 {{declared private here}}
