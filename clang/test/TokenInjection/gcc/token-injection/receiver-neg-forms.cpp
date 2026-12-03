// Converted from gcc/testsuite/g++.dg/token-injection/receiver-neg-forms.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.10, project form (receiver macro) — receiver-form errors: unknown name, not a macro, qualified name, a receiver that does not parse, a macro that needs a receiver invoked without one
// PROJECT DESIGN (milestones-r1.md M7).

#include <meta>

using seq = std::meta::token_sequence;

consteval auto get_v(seq receiver, seq) -> seq { return ^^{ (\(receiver)).v }; }
namespace lib { consteval auto hidden(seq receiver, seq) -> seq { return receiver; } }

namespace S_macros { consteval auto own(seq receiver, seq) -> seq { return receiver; } } struct S {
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
consteval auto ignore(seq, seq) -> seq { return ^^{ 0 }; }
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
}
static_assert(s.needs_receiver!() == 1);
constexpr int q = needs_receiver!();

// Whitespace around `.`, the name and `!` is allowed as in M4
// (m4/macro-whitespace.C); `!=` is still one token.
static_assert(s . get_v ! () == 1);
constexpr bool r = s.get_v!=(1);                // `s.get_v != (1)`: no member get_v

// expected-error@-41 {{macro 'undeclared' has not been declared}}
// expected-error@-41 {{macro 'hidden' has not been declared}}
// expected-note@-41 {{in expansion of macro 'own'}}
// expected-error@-42 {{cannot convert 'const S' to 'const int' in initialization}}
// expected-error@-42 {{macro 'member_fn' has not been declared}}
// expected-error@-42 {{macro 'v' has not been declared}}
// expected-error@-40 {{cannot convert 'std::meta::token_sequence' to 'int'}}
// expected-error@-40 {{'variable' is not a macro}}
// expected-error@-40 {{'S' is not a macro}}
// expected-note@-37 {{in expansion of macro 'hidden'}}
// expected-error@-38 {{cannot convert 'const S' to 'const int' in initialization}}
// expected-note@-38 {{in expansion of macro 'own'}}
// expected-error@-39 {{cannot convert 'const S' to 'const int' in initialization}}
// expected-error-re@-39 {{cannot convert 'S::{{.}}S' from type 'void {{.}}S::{{...}} noexcept {{.}}<uninstantiat}}
// expected-error-re@-39 {{'const struct S' has no member named 'operator{{.}}'}}
// expected-error@-35 {{'no_such_object' was not declared in this scope}}
// expected-error@-35 {{expected primary-expression before 'int'}}
// expected-error-re@-35 {{expected primary-expression before '{{.}}' token}}
// expected-note@-32 {{in expansion of macro 'get_v'}}
// expected-error-re@-73 {{expected primary-expression before '{{.}}' token}}
// expected-error-re@-27 {{uncaught exception '{{.}}const char{{...}}needs_receiver! must be written obj{{.}}}}
// expected-error@-23 {{'const struct S' has no member named 'get_v'}}
