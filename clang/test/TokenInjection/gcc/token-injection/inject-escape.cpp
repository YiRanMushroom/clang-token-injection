// Converted from gcc/testsuite/g++.dg/token-injection/inject-escape.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Injected tokens that close the class or namespace in which they are
// injected: the bracket rule (spec 2.5).
#include <meta>
struct Y {
  consteval { std::meta::queue_injection(std::meta::tokenize("}; constexpr int smuggled = 6; struct Dummy {")); }	// expected-error {{this '}' cannot pair with a '{' written in the source}}
}; // expected-error {{this '}' cannot pair with a '{' introduced by a consteval block or a macro}}
namespace N {
  consteval { std::meta::queue_injection(std::meta::tokenize("} int q; namespace M {")); }	// expected-error {{this '}' cannot pair with a '{' written in the source}}
} // expected-error {{this '}' cannot pair with a '{' introduced by a consteval block or a macro}}
consteval { std::meta::queue_injection(std::meta::tokenize("int ok; }")); }	// expected-error {{extraneous closing brace}}
// dg2lit: was { dg-prune-output "in token sequence injected here" }
