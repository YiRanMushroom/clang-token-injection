// Converted from gcc/testsuite/g++.dg/token-injection/defer-block-neg-2.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note -Xclang -verify-ignore-unexpected=error %s
// In a template, the rest of a block that waits for the instantiation is
// delimited by the braces of the source: a brace opened before the
// dependent call cannot be closed by its expansion, and the expansion
// cannot close the block.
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

// The expansion closes the block at instantiation.
template <class T> void e1(T t) {
  { t.cbrace_r!(); }
}
int x1 = (e1(S{1}), 0);
// expected-error@-12 {{the expansion of macro 'cbrace_r' closes the block in which the macro is called; in a template, the part of a block that waits for the instantiation cannot be left by an expansion}}
// expected-note@-4 {{in token sequence injected here}}

// The source is not balanced: nothing delimits the region.
template <class T> void e2(T t) { { t.cbrace_r!();	// expected-error {{the rest of the block after this macro call, which waits for the instantiation, cannot be delimited}}
// expected-note@-1 {{a macro call in this function template waits for the instantiation with the rest of its block}}
// dg2lit: was { dg-excess-errors "the missing brace at the end of input" }
