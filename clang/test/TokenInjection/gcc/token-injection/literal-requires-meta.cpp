// Converted from gcc/testsuite/g++.dg/token-injection/literal-requires-meta.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// P4380R1 §2 — <meta> must be included in order to write any token sequence literal
// The type of the literal is the library class std::meta::token_sequence, so
// without the header there is no type for it.

// No #include <meta> on purpose.

// TODO(diag): wording assumed; something that names <meta>.
constexpr auto t = ^^{ a + b };   // expected-error {{}}

consteval void f() {
  auto u = ^^{ };                 // expected-error {{}}
}
