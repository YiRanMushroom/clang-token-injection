// Value tokens (an interpolated constant, \(v)) in injected tokens: each use
// is a fresh expression for the constant at the token's location (a literal,
// as for a non-type template argument), so Sema sees what it sees for written
// code: a case label (ActOnFinishSwitchStmt evaluates it again), a default
// member initializer written with '=' (its tokens are cached for a late
// parse, annotation tokens included).
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// expected-no-diagnostics

#include <meta>

enum class E { a, b = 5 };

consteval {
  queue_injection(^^{
    constexpr int pick(int i) {
      switch (i) {
      case \(std::meta::reflect_constant(1)): return 10;
      case \(std::meta::reflect_constant(2)) + 1: return 30;
      default: return 20;
      }
    }
    constexpr int pick_e(E e) {
      switch (e) {
      case \(std::meta::reflect_constant(E::b)): return 5;
      default: return 0;
      }
    }
    constexpr char pick_c(char c) {
      switch (c) {
      case \(std::meta::reflect_constant('x')): return 1;
      default: return 0;
      }
    }
  });
}
static_assert(pick(1) == 10 && pick(3) == 30 && pick(7) == 20);
static_assert(pick_e(E::b) == 5 && pick_e(E::a) == 0);
static_assert(pick_c('x') == 1 && pick_c('y') == 0);

// One sequence injected twice: each injection has its own expressions.
consteval std::meta::token_sequence member(int n) {
  return ^^{ int m = \(std::meta::reflect_constant(n)); int k{\(std::meta::reflect_constant(n + 1))}; double d = \(std::meta::reflect_constant(n * 0.5)); };
}
struct S {
  consteval { queue_injection(member(4)); }
};
static_assert(S{}.m == 4 && S{}.k == 5 && S{}.d == 2.0);
struct T {
  int before = 1, m2 = 2;
  consteval { queue_injection(^^{ int a = \(std::meta::reflect_constant(7)), b = \(std::meta::reflect_constant(8)) + a; }); }
};
static_assert(T{}.a == 7 && T{}.b == 15);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
