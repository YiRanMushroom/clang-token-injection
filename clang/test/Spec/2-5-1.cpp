// recon/spec/behavior.md 2.5, example 1: the bracket rule: an introduced bracket pairs only with another introduced one.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

void ok() {
  consteval { queue_injection(tokenize("{")); }    // opens a block
  int z = 0;
  consteval { queue_injection(tokenize("}")); }    // closes it: the two introduced braces pair with each other
}                                                  // OK: ok() still ends here, as written

void bad1() {
  consteval { queue_injection(tokenize("}")); }    // expected-error {{this '}' cannot pair with a '{' written in the source}}
}                                                  // expected-error {{extraneous closing brace}}

void bad2() {
  consteval { queue_injection(tokenize("{")); }    // ill-formed: the next } in the source closes the
  }                                                // expected-error {{this '}' cannot pair with a '{' introduced by a consteval block or a macro}}
}
