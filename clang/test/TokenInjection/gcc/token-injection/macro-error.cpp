// Converted from gcc/testsuite/g++.dg/token-injection/macro-error.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.4, project form (raw-token macro) — a macro reports failure by throwing or with std::constexpr_error_str; the invocation is then ill-formed
// §3.4's `fun` throws a string; §3.5, §3.8 and §3.12 call
// std::constexpr_error_str(tag, message) and note that "the error produces no
// expansion".
// PROJECT DESIGN (milestones-r1.md, M4): the macro is an ordinary
// consteval function, so a failed invocation is a failed constant evaluation
// of that call.
// TODO(api): std::constexpr_error_str is P2758R5; whether the baseline has it
// is unchecked.  TODO(diag): the error is assumed to be reported at the
// invocation, with the thrown message / constexpr_error_str text in it.

#include <meta>

consteval auto needs_two(std::meta::token_sequence, std::meta::token_sequence t) -> std::meta::token_sequence {
  if (t.size() != 2) {
    throw "needs_two: expected exactly two tokens";
  }
  return ^^{ 2 };
}

consteval auto only_identifiers(std::meta::token_sequence, std::meta::token_sequence t) -> std::meta::token_sequence {
  for (std::meta::token tok : t) {
    if (token_kind_of(tok) != std::meta::token_kind::identifier) {
      std::constexpr_error_str("only_identifiers", "argument must consist of identifiers");
    }
  }
  return ^^{ 1 };
}

// Library functions that throw (identifier_of on a non-identifier token,
// §4.1 "must be an identifier") fail the invocation the same way.
consteval auto first_name(std::meta::token_sequence, std::meta::token_sequence t) -> std::meta::token_sequence {
  return ^^{ \(std::meta::reflect_constant(identifier_of(t[0]).size())) };
}

// The success paths.
static_assert(needs_two!(a b) == 2);
static_assert(only_identifiers!(a b c) == 1);
static_assert(first_name!(abc + 1) == 3);

constexpr int e1 = needs_two!(a b c);
constexpr int e2 = only_identifiers!(a + b);
constexpr int e3 = first_name!(+ abc);

void f() {
  needs_two!(a);
}

// A failing macro that is never invoked is not an error.
consteval auto always_fails() -> std::meta::token_sequence { throw "never invoked"; return ^^{ }; }

// Expected diagnostics, as the compiler reports them (line numbers are absolute).
// expected-error-re@-12 {{uncaught exception '{{.}}const char{{...}}needs_two: expected exactly two toke}}
// expected-error-re@-30 {{constexpr message: argument must consist of identifiers {{.}}only_identifi}}
// expected-error-re@-12 {{uncaught exception of type 'std::meta::exception'; 'what{{..}}': 'token is}}
// expected-error-re@-10 {{uncaught exception '{{.}}const char{{...}}needs_two: expected exactly two toke}}
