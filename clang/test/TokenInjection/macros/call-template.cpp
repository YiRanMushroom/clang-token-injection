// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// expected-no-diagnostics

// Macro calls in templates wait for the instantiation, with the rest of the
// innermost block (milestones-r1 Part 26; GCC defer-block-*.C, T3-DEPMAC):
// nothing in the deferred region is checked at the definition.

#include <meta>

using seq = std::meta::token_sequence;

consteval seq bad(seq, seq) { return ^^{ undeclared_name; }; }

template <class T> void f() {
  bad!();
}
