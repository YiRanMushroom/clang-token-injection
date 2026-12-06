// Converted from gcc/testsuite/g++.dg/token-injection/report-tokens.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P3294R2 §4.6 — __report_tokens(e) prints a token sequence during constant evaluation

#include <meta>
#include <string_view>
using namespace std::literals;

constexpr auto t1 = ^^{ c = };
constexpr auto t2 = ^^{ a + b; };

// TODO(diag): output format and stream are not specified by the paper; the
// patterns assume a note at the call site containing the token spellings.
consteval {
  __report_tokens(^^{ \(t1) \(t2) });   // expected-note {{c = a + b;}}
}

consteval {
  __report_tokens(^^{ int \(std::meta::id("get_"sv, 1)) = \(std::meta::reflect_constant(42)); });   // expected-note {{get_1}}
}

consteval {
  __report_tokens(^^{ });   // expected-note {{}}
}
