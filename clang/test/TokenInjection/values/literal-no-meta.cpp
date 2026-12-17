// A token sequence literal needs no <meta>: std::meta::token_sequence is a
// built-in type (spec 1.2, user ruling 2026-12-09; T1-LIT before it).
//
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// expected-no-diagnostics

constexpr auto t = ^^{ a + b };
static_assert(t.size() == 3);

namespace std::meta {}
consteval void f() {
  auto u = ^^{ };
}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
