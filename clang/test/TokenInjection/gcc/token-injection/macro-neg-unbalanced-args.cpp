// Converted from gcc/testsuite/g++.dg/token-injection/macro-neg-unbalanced-args.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3, project form (raw-token macro) — delimiters in a macro argument must balance
// DECISION NEEDED: which brackets must balance inside a macro argument.
// milestones-r1.md M4: "the brackets only have to pair up".  Assumed: the
// contents end at the bracket matching the opening one, and all three kinds
// must nest properly inside it.  That is stricter than a token sequence
// literal (where only braces must balance, §2).  `< >` is never tracked.

#include <meta>

consteval auto ignore(std::meta::token_sequence, std::meta::token_sequence) -> std::meta::token_sequence { return ^^{ 1 }; }

constexpr int ok1 = ignore!( ( [ { } ] ) );
constexpr int ok2 = ignore![ ( ) ];
constexpr int ok3 = ignore!{ [ ] };

constexpr int a = ignore!( } );
constexpr int b = ignore!( { );
constexpr int c = ignore!( [ );
constexpr int d = ignore!( ( ] ) );
constexpr int e = ignore![ ) ];

// The argument ends at the first unmatched `)`; the rest is ordinary code.
constexpr int f = ignore!( ) ) );

// Expected diagnostics, as the compiler reports them (line numbers are absolute).

// expected-error-re@-11 {{mismatched '{{.}}' in macro argument}}
// expected-error-re@-11 {{mismatched '{{.}}' in macro argument}}
// expected-error-re@-11 {{mismatched '{{.}}' in macro argument}}
// expected-error-re@-11 {{mismatched '{{.}}' in macro argument}}
// expected-error-re@-11 {{mismatched '{{.}}' in macro argument}}
// expected-note@-9 {{in expansion of macro 'ignore'}}
// expected-error-re@-10 {{expected ',' or ';' before '{{.}}' token}}
