// Converted from gcc/testsuite/g++.dg/token-injection/seq-var-neg.C by dg2lit.py
// XFAIL: *
// clang: needs raw-token macro calls name! with a token sequence variable (T2-CALL).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Project design (user decision 2026-12-01): `name!` with a token sequence variable — what is not accepted

#include <meta>

using seq = std::meta::token_sequence;

constexpr auto two = ^^{ (1 + 1) };
constexpr auto empty = ^^{ };
constexpr auto half = ^^{ 1 + };
constexpr auto stmts = ^^{ int k = 0; ++k; };
constexpr auto op = ^^{ + 1 };

// Spliced (2026-12-02): the tokens replace `name!` in the token stream; only
// what does not parse in place is an error.
int e1 = empty!;
int e2 = half! 2;
int e3 = stmts!;
int e4 = 1 op!;                                 // 1 + 1
int ok1 = empty! 5;                             // 5

// Only variables of type token_sequence.
constexpr int number = 1;
int e5 = number!;
consteval auto fn(seq, seq) -> seq { return ^^{ 1 }; }
int e6 = fn!;                                   // fn!()
int e7 = nothing!;

// `name!(...)`: the variable is expanded, the brackets are what follows.
int e8 = two!(1);                               // (1 + 1)(1)

// Statement position: the token after `!` decides (M7's list).
void statements() {
  int v = 0;
  two! * 3;                                     // (1 + 1) * 3;
  stmts!
  stmts!                                        // k again
  v = two!;
}

// Member-declaration position takes member-declarations.
struct M {
  two!
};

// In a template, a value that depends on a template parameter.
template <int N>
consteval auto make() -> seq { return ^^{ \(N) }; }
template <int N>
struct T {
  static constexpr auto dep = make<N>();
  static constexpr auto fixed = ^^{ 3 };
  static constexpr int a = fixed!;
  static constexpr int b = dep!;
  dep!
};
template <int N>
int f() {
  constexpr auto local = make<N>();
  return local!;
}

// expected-error@-47 {{expected primary-expression before ';' token}}
// expected-note@-46 {{in expansion of macro 'stmts'}}
// expected-error@-54 {{expected primary-expression before 'int'}}
// expected-error-re@-55 {{expected unqualified-id before '{{..}}' token}}
// expected-error@-43 {{expected ',' or ';' before '!' token}}
// expected-error@-41 {{'nothing' was not declared in this scope}}
// expected-error-re@-39 {{'{{.}}1 {{.}} 1{{.}}' cannot be used as a function}}
// expected-note@-33 {{in expansion of macro 'stmts'}}
// expected-error@-60 {{redeclaration of 'int k'}}
// expected-note@-29 {{in expansion of macro 'two'}}
// expected-error@-65 {{expected unqualified-id before numeric constant}}
// expected-error-re@-66 {{expected '{{.}}' before numeric constant}}
// expected-error@-21 {{'dep!': the value of 'T<N>::dep' depends on a template parameter; expa}}
// expected-error@-21 {{'dep!': the value of 'T<N>::dep' depends on a template parameter; expa}}
// Round 3: `local!` in f waits for the instantiation with the rest of
// its block, where the value is known (seq-var-in-template.C).
