// Converted from gcc/testsuite/g++.dg/token-injection/receiver-neg-forms.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -ferror-limit=0 -Xclang -verify %s
// P4380R1 §3.10, project form (receiver macro) — receiver-form errors: unknown name, not a macro, qualified name, a receiver that does not parse, a macro that needs a receiver invoked without one
// PROJECT DESIGN (milestones-r1.md M7).

#include <meta>

using seq = std::meta::token_sequence;

consteval auto get_v(seq receiver, seq) -> seq { return ^^{ (\(receiver)).v }; } consteval get_v!(...) = get_v; consteval get_v!(this auto&&, ...) = get_v;
namespace lib { consteval auto hidden(seq receiver, seq) -> seq { return receiver; } consteval hidden!(...) = hidden; consteval hidden!(this auto&&, ...) = hidden; }

namespace S_macros { consteval auto own(seq receiver, seq) -> seq { return receiver; } consteval own!(...) = own; consteval own!(this auto&&, ...) = own; } struct S {
  int v;
  int member_fn() const;
  friend consteval auto S_macros::own(seq receiver, seq) -> seq;
};
constexpr S s{1};
int plain(int);
int variable;

// The name is not found by ordinary lookup.
constexpr int a = s.undeclared!();
constexpr int b = s.hidden!();                  // in namespace lib, not visible
constexpr int c = s.own!();                     // a raw-token member macro: expands to `s`, which is the error
constexpr int d = s.member_fn!();               // members that are not macros are ignored
constexpr int e = s.v!();

// The name is found but is not a macro.
constexpr int f = s.plain!();
constexpr int g = s.variable!();
constexpr int h = s.S!();

// After the dot: a name, possibly qualified (receiver-qualified.C); a class
// qualifier means the member macros of that class only.
constexpr int i = s.lib::hidden!();             // accepted since 2026-12-01; the error is in what it expands to
constexpr int j = s.S::own!();
constexpr int k = s.~S!();
constexpr int l = s.operator+!();

// The receiver must parse as an expression (the compiler parses it to find
// its extent), even if the macro would not use it.
consteval auto ignore(seq, seq) -> seq { return ^^{ 0 }; } consteval ignore!(this auto&&, ...) = ignore;
constexpr int m = no_such_object.ignore!();
constexpr int n = int.ignore!();                // a type is not a postfix-expression
constexpr int o = (1 +).ignore!();

// Without a receiver the same function is an M4 invocation with an empty
// `receiver`: here the expansion `().v` is the error.
constexpr int p = get_v!();
// A macro can check and say so itself.
consteval auto needs_receiver(seq receiver, seq) -> seq {
  if (receiver.empty()) throw "needs_receiver! must be written obj.needs_receiver!()";
  return ^^{ (\(receiver)).v };
} consteval needs_receiver!(...) = needs_receiver; consteval needs_receiver!(this auto&&, ...) = needs_receiver;
static_assert(s.needs_receiver!() == 1);
constexpr int q = needs_receiver!(); // expected-note {{in call to 'needs_receiver(}}

// Whitespace around `.`, the name and `!` is allowed as in M4
// (m4/macro-whitespace.C); `!=` is still one token.
static_assert(s . get_v ! () == 1);
constexpr bool r = s.get_v!=(1);                // `s.get_v != (1)`: no member get_v

// clang: Clang's wording (T2-CALL).
// expected-error@24 {{there is no macro 'undeclared!'}}
// expected-error@25 {{there is no macro 'hidden!'}}
// clang: Clang's wording; a conversion error is reported at the declared
// clang: name, outside the expansion (no note).
// expected-error@26 {{there is no macro 'own!'}}
// expected-error@27 {{there is no macro 'member_fn!'}}
// expected-error@28 {{there is no macro 'v!'}}
// clang: Clang's wording.
// expected-error@31 {{there is no macro 'plain!'}}
// expected-error@32 {{there is no macro 'variable!'}}
// expected-error@33 {{there is no macro 'S!'}}
// clang: Clang's wording; a conversion error is reported at the declared
// clang: name, outside the expansion (no note).
// expected-error@37 {{no viable conversion from 'const S' to 'const int'}}
// expected-error@38 {{there is no macro 'own!'}}
// clang: Clang's wording; not a macro call, so the parse goes on at '!'.
// expected-error@39 {{reference to destructor must be called; did you mean to call it with no arguments?}}
// expected-error@39 {{cannot initialize a variable of type 'const int' with an rvalue of type 'void'}}
// expected-error@39 {{expected ';' after top level declarator}}
// expected-error@40 {{no member named 'operator+' in 'S'}}
// expected-error@40 {{expected ';' after top level declarator}}
// clang: Clang's wording.
// expected-error@45 {{use of undeclared identifier 'no_such_object'}}
// expected-error@46 {{expected '(' for function-style cast or type construction}}
// expected-error@47 {{expected expression}}
// expected-note@51 {{in expansion of macro 'get_v'}}
// clang: Clang's wording; an error in the expansion is reported at the call.
// expected-error@51 {{expected expression}}
// clang: not a constant expression; the reason is a note.
// expected-error@58 {{expansion of macro 'needs_receiver!' is not a constant expression}}
// expected-note@54 {{uncaught exception of type 'const char *'}}
// expected-error@63 {{no member named 'get_v' in 'S'}}
