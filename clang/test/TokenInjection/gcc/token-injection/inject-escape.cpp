// Converted from gcc/testsuite/g++.dg/token-injection/inject-escape.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Injected tokens that close the class or namespace in which they are
// injected: the same clear message as for a macro expansion
// (combination test, 2026-12-02).
#include <meta>
struct Y {
  consteval { std::meta::queue_injection(std::meta::tokenize("}; constexpr int smuggled = 6; struct Dummy {")); }	// expected-error {{injected tokens close the class definition in which they are injected}}
};
namespace N {
  consteval { std::meta::queue_injection(std::meta::tokenize("} int q; namespace M {")); }	// expected-error {{injected tokens close the namespace definition in which they are injected}}
}
consteval { std::meta::queue_injection(std::meta::tokenize("int ok; }")); }	// expected-error-re {{unexpected {{...}} in injected token sequence}}
// dg2lit: was { dg-prune-output "in token sequence injected here" }
