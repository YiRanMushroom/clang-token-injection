// recon/spec/behavior.md 3.4, example 5: choosing among accepting declarations: positions ranked as in overload resolution, ... worse than any parameter, no ... wins a tie, otherwise ambiguous.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: the implementations; each gives another result.
constexpr char chosen(char c) { return c; }
consteval seq impl_a(seq, seq) { return ^^{ chosen('a') }; }
consteval seq impl_b(seq, seq) { return ^^{ chosen('b') }; }
consteval seq impl_c(seq, seq) { return ^^{ chosen('c') }; }
consteval seq impl_d(seq, seq) { return ^^{ chosen('d') }; }
consteval seq impl_e(seq, seq) { return ^^{ chosen('e') }; }

consteval pick!(int, ...)      = impl_a;
consteval pick!(int, int, ...) = impl_b;
consteval pick!(int, int)      = impl_c;

void use() {   // added: a function around the statements
pick!(1, x y z);             // impl_a: only it accepts
pick!(1, 2, x y z);          // impl_b: position 2 is a parameter there, `...` in impl_a
pick!(1, 2);                 // impl_c: equal to impl_b in every position, and has no `...`
}
static_assert(pick!(1, x y z) == 'a');
static_assert(pick!(1, 2, x y z) == 'b');
static_assert(pick!(1, 2) == 'c');

consteval amb!(long, int, ...) = impl_d;
consteval amb!(int, ...)       = impl_e;
void use2() {
amb!(1, 2);                  // expected-error {{call of macro 'amb!' is ambiguous}}
}
