// recon/spec/behavior.md 3.4, example 7: no mixing: at a position the call has, one declaration with a written type and another with ... make the call ill-formed; a declaration that does not reach the position does not count.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: the implementations; each gives another result.
consteval seq impl_f(seq, seq) { return ^^{ 'f' }; }
consteval seq impl_g(seq, seq) { return ^^{ 'g' }; }

consteval mix!(int, ...) = impl_f;
consteval mix!(int, int) = impl_g;
void use() {   // added: a function around the statements
mix!(1, 2);                  // expected-error {{argument 2 of the call of macro 'mix!' is '...' in a declaration found for the call and has a written type in another}}
mix!(1);                     // OK: impl_f; the call has no position 2
}
static_assert(mix!(1) == 'f');   // added
