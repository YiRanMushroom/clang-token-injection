// Converted from gcc/testsuite/g++.dg/token-injection/inject-queue-non-sequence.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §4.1 — queue_injection takes a std::meta::token_sequence; reflections and strings are not accepted
// token_sequence is a type distinct from std::meta::info (§4) with no
// conversion from it, so these fail in overload resolution.

#include <meta>
#include <gtl/tokens>

// clang: a block whose body is invalid is an error too. queue_injection is
// found by argument-dependent lookup only: with a string it is undeclared.
struct S {
  consteval { // expected-error {{could not evaluate consteval block}}
    queue_injection(^^int);                 // expected-error {{}}
  }
  consteval { // expected-error {{could not evaluate consteval block}}
    queue_injection(std::meta::info{});     // expected-error {{}}
  }
  consteval { // expected-error {{could not evaluate consteval block}}
    queue_injection("int x;");              // expected-error 2 {{}}
  }
};

// Anything convertible to token_sequence is fine: a list_builder (§2.1
// `queue_injection(forwarders)`).
struct T {
  consteval {
    auto lb = gtl::list_builder();
    lb += ^^{ int a; };
    lb += ^^{ int b; };
    queue_injection(lb);
  }
};
static_assert(sizeof(T) == 2 * sizeof(int));
