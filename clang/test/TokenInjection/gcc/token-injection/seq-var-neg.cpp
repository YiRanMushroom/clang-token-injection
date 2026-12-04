// Converted from gcc/testsuite/g++.dg/token-injection/seq-var-neg.C by dg2lit.py
// clang: Clang's wording; an error in an expansion is reported at the call
// clang: (GCC: at the token of the sequence, the call in a note).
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
consteval auto make() -> seq { return ^^{ \(std::meta::reflect_constant(N)) }; }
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

// expected-error@20 {{expected expression}}
// expected-error@22 {{expected '(' for function-style cast or type construction}}
// expected-error@22 {{expected unqualified-id}}
// expected-error@28 {{expected ';' after top level declarator}}
// expected-error@31 {{use of undeclared identifier 'nothing'}}
// expected-error@34 {{called object type 'int' is not a function or function pointer}}
// clang: Clang warns of the unused value (-Wunused-value, on by default).
// expected-warning@39 {{expression result unused}}
// expected-error@41 {{redefinition of 'k'}}
// expected-error@47 {{expected member name or ';' after declaration specifiers}}
// expected-error@47 {{expected ')'}}
// expected-error-re@58 {{'dep!': the value of '{{.*}}dep' depends on a template parameter; expa}}
// expected-error-re@59 {{'dep!': the value of '{{.*}}dep' depends on a template parameter; expa}}
// clang: upstream Clang reports an erroneous in-class initializer of a
// clang: constexpr static member again (also for an undeclared name).
// expected-error@58 {{constexpr variable 'b' must be initialized by a constant expression}}
// Round 3: `local!` in f waits for the instantiation with the rest of
// its block, where the value is known (seq-var-in-template.C).
// clang: until T3-DEPMAC (rest-of-block deferral) it is an error as in a
// clang: class template.
// expected-error-re@64 {{'local!': the value of '{{.*}}local' depends on a template parameter; expa}}
