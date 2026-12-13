// recon/spec/behavior.md 3.4, example 2: arguments are parsed only to find their types; the tokens are inserted unchanged.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: show_int of example 1, and print_int overloaded so that the result
// tells whether the inserted argument is still the int `1`.
constexpr int print_int(int) { return 1; }
constexpr int print_int(long) { return 2; }
consteval seq show_int(seq, seq a)    { return ^^{ print_int(\(a)) }; }

consteval pass!(long) = show_int;
void use() {   // added: a function around the statement
pass!(1);        // OK: int -> long is accepted for choosing; the tokens `1` are inserted unchanged
}
static_assert(pass!(1) == 1);
