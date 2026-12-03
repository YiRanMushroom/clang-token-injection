// Converted from gcc/testsuite/g++.dg/token-injection/inject-lookup-at-injection.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — plain tokens are only lexed where written; name lookup happens in the injection context (unhygienic)

#include <meta>

constexpr int value = 1;            // visible where the tokens are written

namespace lib {
  consteval std::meta::token_sequence get_value() {
    // `value` here is only a token; ::value is not bound.
    return ^^{ static constexpr int result = value; };
  }
  consteval std::meta::token_sequence get_bound_value() {
    // An interpolated reflection IS the entity: no lookup at injection.
    return ^^{ static constexpr int bound = \(^^::value); };
  }
}

struct A {
  static constexpr int value = 10;  // found instead, at the injection point
  consteval {
    queue_injection(lib::get_value());
    queue_injection(lib::get_bound_value());
  }
};

namespace M {
  constexpr int value = 100;
  consteval { queue_injection(lib::get_value()); }
}

consteval { queue_injection(lib::get_value()); }

static_assert(A::result == 10);
static_assert(A::bound == 1);
static_assert(M::result == 100);
static_assert(::result == 1);
