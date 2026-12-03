// Converted from gcc/testsuite/g++.dg/token-injection/macro-neg-incomplete-stmt.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.11, project form (raw-token macro) — in statement position an expansion may leave a ( open or close one it did not open
// PROJECT DESIGN (milestones-r1.md, M4): the returned tokens are parsed in
// place as statements together with the tokens following the invocation, so
// `n += 1` followed by the written `;` is fine (macro-stmt-position.C).
// DECIDED (user, 2026-12-02): expansions are spliced into the token stream
// like C macros.  There is no bracket-balance rule for ( and [: an expansion
// is wrong only if the resulting token stream does not parse.

#include <meta>

using seq = std::meta::token_sequence;

consteval auto open_call(seq, seq) -> seq { return ^^{ g( }; }
consteval auto close_paren(seq, seq) -> seq { return ^^{ ) }; }
consteval auto half_if(seq, seq) -> seq { return ^^{ if ( }; }

void g(int = 0);

void f() {
  open_call!();
}

void h() {
  g(1 close_paren!();
}

void i() {
  half_if!() true) { }
}

// An expansion cannot leave a `{` open at all: a token sequence must have
// balanced braces (§2), so such a value cannot be built.

// Expected diagnostics, as the compiler reports them (line numbers are absolute).

// expected-note@-16 {{in expansion of macro 'open_call'}}
// expected-error@-17 {{expected primary-expression before ';' token}}
