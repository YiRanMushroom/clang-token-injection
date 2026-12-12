// recon/spec/behavior.md 2.2, example 1: queue_injection(namespace, tokens): parsed in that namespace, names looked up from it.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

namespace A { }

struct Host {
  static constexpr int hm = 1;

  consteval { queue_injection(^^A, ^^{ struct Made { int v = 1; }; }); }
  A::Made made;                                    // OK: A::Made exists and is complete here

  consteval { queue_injection(^^A, ^^{ int k = hm; }); }   // expected-error {{use of undeclared identifier 'hm'}}
};

static_assert(sizeof(A::Made) == sizeof(int) && A::Made{}.v == 1);
