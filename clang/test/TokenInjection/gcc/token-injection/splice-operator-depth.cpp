// Converted from gcc/testsuite/g++.dg/token-injection/splice-operator-depth.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// An operator macro whose expansion selects itself again is stopped by
// the expansion depth limit.
#include <meta>
using seq = std::meta::token_sequence;

struct R { int v; };
consteval seq rec_impl(seq r, seq a) { return ^^{ \(r) * \(a) }; }
consteval operator*(R, R) = rec_impl;
R rr = R{1} * R{2};
// clang: reported at the expression in the source, as for raw-token macros
// (GCC: at the operator in the implementation's literal).
// expected-error@-3 {{macro expansions and injections nested more than 256 deep (use '-fexpansion-depth=' to increase the maximum)}}
// dg2lit: was { dg-prune-output "in expansion of" }
// dg2lit: was { dg-prune-output "skipping" }
