// Converted from gcc/testsuite/g++.dg/token-injection/splice-operator-depth.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// An operator macro whose expansion selects itself again is stopped by
// the expansion depth limit.
#include <meta>
using seq = std::meta::token_sequence;

struct R { int v; };
consteval seq rec_impl(seq r, seq a) { return ^^{ \(r) * \(a) }; }
[[=std::meta::macro_expr(^^rec_impl)]] decltype(auto) operator*(R, R) = default;
R rr = R{1} * R{2};
// expected-error@-3 {{macro expansions nested more than 256 deep}}
// dg2lit: was { dg-prune-output "in expansion of" }
// dg2lit: was { dg-prune-output "skipping" }
