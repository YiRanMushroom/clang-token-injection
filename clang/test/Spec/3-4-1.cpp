// recon/spec/behavior.md 3.4, example 1: declarations of one name overload each other; parameters say for which argument types a declaration is meant.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: the two functions the inserted tokens call.
constexpr int print_int(int v) { return 100 + v; }
constexpr double print_double(double v) { return 200 + v; }

consteval seq show_int(seq, seq a)    { return ^^{ print_int(\(a)) }; }
consteval seq show_double(seq, seq a) { return ^^{ print_double(\(a)) }; }

consteval show!(int)    = show_int;
consteval show!(double) = show_double;

void use() {   // added: a function around the statements
show!(1);        // show_int;    reads as  print_int(1)
show!(1.5);      // show_double; reads as  print_double(1.5)
show!("text");   // expected-error {{no macro 'show!' accepts the arguments}}
}
static_assert(show!(1) == 101 && show!(1) == print_int(1));
static_assert(show!(1.5) == 201.5 && show!(1.5) == print_double(1.5));
