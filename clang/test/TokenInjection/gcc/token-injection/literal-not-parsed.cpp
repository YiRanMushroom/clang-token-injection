// Converted from gcc/testsuite/g++.dg/token-injection/literal-not-parsed.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P3294R2 §4 — tokens are neither parsed nor looked up where the literal is written

#include <meta>

// None of these names are declared; none of this is grammatical.
constexpr auto t1 = ^^{ no_such_type no_such_var = no_such_fn(1, 2); };
constexpr auto t2 = ^^{ class class return return 1 2 3 . . . };
constexpr auto t3 = ^^{ template <typename> struct ; else };

// Inside a template the tokens are not subject to two-phase lookup either.
template <class T>
consteval std::meta::token_sequence in_template() {
  return ^^{ T::nonexistent<<<>>> typename typename };
}
static_assert(in_template<int>() == in_template<int>());
