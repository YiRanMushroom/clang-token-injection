// Converted from gcc/testsuite/g++.dg/token-injection/macro-escape-neg-4.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note -Xclang -verify-ignore-unexpected=error %s
// A macro expansion may not close the namespace definition in which the
// macro is called (user decision 2026-12-02).
#include <meta>
using seq = std::meta::token_sequence;
struct S { int v; };
consteval seq obrace(seq, seq) { return std::meta::tokenize("{"); }
consteval seq cbrace(seq, seq) { return std::meta::tokenize("}"); }
consteval seq cbrace_r(seq, seq) { return std::meta::tokenize("}"); }
consteval seq close_open(seq, seq) { return std::meta::tokenize("} void next_fn() {"); }
consteval seq whole_fn(seq, seq) { return std::meta::tokenize("int made() { return 1; }"); }
consteval seq fn_head(seq, seq) { return std::meta::tokenize("int headed() {"); }
consteval seq class_head(seq, seq) { return std::meta::tokenize("struct Made { int m;"); }
consteval seq ns_head(seq, seq) { return std::meta::tokenize("namespace made_ns { int in_ns = 1;"); }
namespace e4 { cbrace!() }

// expected-error@-9 {{the expansion of macro 'cbrace' closes the namespace definition in which the macro is called}}
// dg2lit: was { dg-prune-output "in expansion of macro" }
// dg2lit: was { dg-excess-errors "what the stray tokens after the escape give" }
