// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// A constructor template delegating to a consteval constructor with
// value-dependent arguments: the delegated call is an immediate invocation
// (a ConstantExpr) while the template is parsed.
struct S {
  int n;
  consteval S(int i) : n(i) {}
  template <int N> constexpr S(const char (&)[N]) : S(N - 1) {}
};
constexpr S s = "ab";
static_assert(s.n == 2);

struct U {
  int n;
  consteval U(int i) : n(i) {}
  template <class X> constexpr U(X x) : U(int(x)) {}
};
constexpr U u = 3.0;
static_assert(u.n == 3);

struct T {
  int n;
  consteval T(int i) : n(i) {}
  consteval T(char c) : T(int(c)) {}
};
static_assert(T('a').n == 'a');
