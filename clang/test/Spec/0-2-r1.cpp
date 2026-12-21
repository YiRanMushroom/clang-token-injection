// The tokens a consteval block of a template inserts must be complete; the block runs at the definition,
// where current_input() (2.9) sees what follows it (restrictive spec 3a.3).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
template <class T> struct A {
  consteval {
    if (token_at(current_input()).is_empty()) throw "at the end";
    queue_injection(^^{ static constexpr int v = sizeof(T); });
  }
  int after;
};
static_assert(A<long>::v == sizeof(long));
// Incomplete tokens: an error, a missing ';'.
template <class T> struct C {
  consteval { queue_injection(^^{ int fine }); }  // expected-error {{expected ';' at end of declaration list}}
};
C<int> c;
// The end itself may be given.
template <class T> struct D {
  consteval { queue_resume_at(current_input()); }
};
D<int> d;
