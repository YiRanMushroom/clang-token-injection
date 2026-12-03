// Converted from gcc/testsuite/g++.dg/token-injection/macro-scoping.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3, project form (raw-token macro) — the name before `!` is found by ordinary function-name lookup
// The paper describes no lookup rules for macros.  PROJECT DESIGN
// (milestones-r1.md, M4): a macro is an ordinary consteval function, so
// unqualified lookup, hiding, using-declarations, using-directives,
// declaration order and using-declarations work as for any function call.
// Every macro has the same signature (receiver, args), so there is nothing
// to overload on: two visible macros of one name are ambiguous.

#include <meta>

using seq = std::meta::token_sequence;

consteval auto one(seq, seq) -> seq { return ^^{ 1 }; }

namespace lib {
  consteval auto two(seq, seq) -> seq { return ^^{ 2 }; }
  consteval auto one(seq, seq) -> seq { return ^^{ 11 }; }   // hides ::one in here
  static_assert(one!() == 11);
  static_assert(two!() == 2);
}

static_assert(one!() == 1);

namespace user {
  using lib::two;
  static_assert(two!() == 2);
  static_assert(one!() == 1);
}

namespace user2 {
  using namespace lib;
  static_assert(two!() == 2);
}

constexpr int a = two!();

constexpr int b = later!();
consteval auto later(seq, seq) -> seq { return ^^{ 3 }; }
static_assert(later!() == 3);

// A namespace-scope macro is usable inside a class and a function body.
struct S {
  static constexpr int w = one!();
};
static_assert(S::w == 1);
constexpr int f() { return one!() + 1; }
static_assert(f() == 2);

// A block-scope function declaration is found first; it redeclares ::one.
constexpr int g() {
  consteval auto one(seq, seq) -> seq;
  return one!();
}
static_assert(g() == 1);

// Using-declarations that bring in two macros of one name: ambiguous, as
// for two functions with the same signature.
namespace more { consteval auto one(seq, seq x) -> seq { return x; } }
namespace merged {
  using ::one;
  using more::one;
  constexpr int amb = one!(7);
}
namespace picked {
  using more::one;
  static_assert(one!(7) == 7);
}

// DECISION NEEDED: argument-dependent lookup for a macro invocation.
// Every argument has type std::meta::token_sequence, so ordinary ADL would add
// namespace std::meta to the lookup of any unqualified `name!(x)` that has at
// least one argument, making e.g. `id!(x)` or `tokenize!(x)` find the library
// functions (those are not viable or do not return a sequence, but a
// same-named user function could become ambiguous with a future library
// one).  Assumed: ordinary rules, ADL included; nothing in namespace std::meta
// is invoked here, so the test does not depend on the choice.
namespace adl_free { consteval auto id(seq, seq x) -> seq { return x; } static_assert(id!(5) == 5); }

// Macros are declared at namespace scope (2026-12-02): a static member
// function written like a macro is not one, inside the class or outside.
//
struct T {
  static consteval auto five(seq, seq) -> seq { return ^^{ 5 }; }
  static constexpr int early = five!();
  int late() { return five!(); }
};

// Expected diagnostics, as the compiler reports them (line numbers are absolute).
// expected-error@-54 {{macro 'two' has not been declared}}
// expected-error@-53 {{macro 'later' has not been declared}}
// expected-error-re@-29 {{call of overloaded 'one{{.}}std::meta::token_sequence, std::meta::token_se}}
// expected-note@-30 {{there are 2 candidates}}
// expected-note-re@-80 {{candidate 1: 'consteval seq one{{.}}seq, seq{{.}}'}}
// expected-note-re@-36 {{candidate 2: 'consteval seq more::one{{.}}seq, seq{{.}}'}}
// expected-error-re@-11 {{'static consteval seq T::five{{.}}seq, seq{{.}}' is a member function: macros are declared at namespace scope}}
// expected-error-re@-11 {{'static consteval seq T::five{{.}}seq, seq{{.}}' is a member function: macros are declared at namespace scope}}
// expected-note@-14 {{a class associates a macro with itself by a friend declaration}}
