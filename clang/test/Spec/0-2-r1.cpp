// recon/spec/behavior.md 0.2 (SPEC-FE-REVIEW-1213): at an instantiation the tokens a construct inserts
// must be complete, and current_input() (2.9) there is at the end: token_at gives the empty token, and
// queue_resume_at may only be given that place.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
// 0.2: at an instantiation current_input() is at the end.
template <class T> struct A {
  consteval {
    if (!token_at(current_input()).is_empty()) throw "not at the end";
    queue_injection(^^{ static constexpr int v = sizeof(T); });
  }
  int after;
};
static_assert(A<long>::v == sizeof(long));
// queue_resume_at only to the end there.
template <class T> struct B {
  consteval { queue_resume_at(next_input(current_input())); }  // expected-error {{could not evaluate consteval block}}
  int after;
};
B<int> b;
// Incomplete tokens at an instantiation: an error there, a missing ';'.
template <class T> struct C {
  consteval { queue_injection(^^{ int fine }); }  // expected-error {{expected ';' at end of declaration list}}
};
C<int> c;
// A macro call at an instantiation: current_input() at the end too.
consteval token_sequence end_impl(token_sequence, token_sequence) {
  if (!token_at(current_input()).is_empty()) throw "macro: not at the end";
  return ^^{ 1 };
}
consteval at_end!(int) = end_impl;
consteval at_end!(double) = end_impl;
template <class T> int f(T t) { int x = at_end!(t); return x; }
int g = f(1);
// The end itself may be given.
template <class T> struct D {
  consteval { queue_resume_at(current_input()); }
};
D<int> d;
