// recon/spec/behavior.md 2.1, example 6: errors: an escaping exception, a caught one, an error in the injected tokens.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval { throw 1; }                             // expected-error {{}}
consteval {
  try { throw 1; } catch (int) { }                 // OK: caught inside the block
  queue_injection(^^{ int still_injected; });
}
consteval { queue_injection(^^{ int x = "no"; }); }   // expected-error {{cannot initialize a variable of type 'int'}}
                                                      //   with a note pointing at the block

int *use_still_injected = &still_injected;
