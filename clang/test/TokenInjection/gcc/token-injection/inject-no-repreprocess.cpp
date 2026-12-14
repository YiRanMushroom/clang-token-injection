// Converted from gcc/testsuite/g++.dg/token-injection/inject-no-repreprocess.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2 — token sequences operate after preprocessing: a macro name captured alone is just an identifier at injection

#include <meta>

#define PLUS_ONE(x) ((x) + 1)

// Expanded when written: fine.
consteval { queue_injection(^^{ constexpr int a = PLUS_ONE(1); }); }
static_assert(a == 2);

// Not followed by `(`, so the function-like macro is not invoked here; the
// identifier token is captured.
// TODO(diag): the undeclared-name error is expected at this token (§2.11), once
// per injection below.
// clang: errors in injected tokens are reported at the injection site (the
// spelling is an "expanded from here" note); Clang names the macro once.
constexpr auto name_only = ^^{ PLUS_ONE };
constexpr auto call = ^^{ constexpr int b = \(name_only) (1); };

// `PLUS_ONE` is looked up as an ordinary (undeclared) name here.
consteval { queue_injection(call); }   // expected-note {{injected here}} expected-error {{'PLUS_ONE' is defined as a function-like macro}}

// The same through the + operator.
constexpr auto call2 = ^^{ constexpr int c = } + name_only + ^^{ (1); };
consteval { queue_injection(call2); }  // expected-note {{injected here}} expected-error {{'PLUS_ONE' is defined as a function-like macro}}
