// A token sequence literal needs <meta> (T1-LIT).
//
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

constexpr auto t = ^^{ a + b }; // expected-error {{a token sequence literal requires 'std::meta::token_sequence'; include <meta>}}

namespace std::meta {}
consteval void f() {
  auto u = ^^{ };               // expected-error {{a token sequence literal requires 'std::meta::token_sequence'; include <meta>}}
}
