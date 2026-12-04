// Converted from gcc/testsuite/g++.dg/token-injection/receiver-neg-flag-off.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.10, project form (receiver macro) — obj.name!(...) and ptr->name!(...) are recognised only with -fproc-macro
// PROJECT DESIGN.  The functions themselves are ordinary consteval functions
// and need only -ftoken-injection; the `!` syntax needs -fproc-macro.

#include <meta>

consteval auto twice(std::meta::token_sequence receiver, std::meta::token_sequence)
    -> std::meta::token_sequence {
  return ^^{ ((\(receiver)).m * 2) };
}

struct S { int m; };
constexpr S x{1};
constexpr const S* p = &x;

// Calling the function directly is fine without the flag.
static_assert(twice(^^{ x }, ^^{ }) == ^^{ ((x).m * 2) });

constexpr int a = x.twice!();
constexpr int b = p->twice!();
constexpr int c = x.m!();
constexpr int d = twice!(x);

// clang: Clang's wording; without -fproc-macro '!' is the operator.
// expected-error@22 {{no member named 'twice' in 'S'}}
// expected-error@22 {{expected ';' after top level declarator}}
// expected-error@23 {{no member named 'twice' in 'S'}}
// expected-error@23 {{expected ';' after top level declarator}}
// expected-error@24 {{expected ';' after top level declarator}}
// expected-error@25 {{cannot initialize a variable of type 'const int' with an lvalue of type 'auto (std::meta::token_sequence, std::meta::token_sequence) -> std::meta::token_sequence'}}
// expected-error@25 {{expected ';' after top level declarator}}
