// recon/spec/behavior.md 1.2, example 2: token_sequence is the built-in type decltype(^^{}).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics

// no #include, no import
consteval auto make() { return ^^{ int x = 1; }; }          // OK
using seq2 = decltype(^^{});                                 // OK: the same type as std::meta::token_sequence
static_assert(make().size() == 5);                           // OK: a member of the built-in type

static_assert(__is_same(seq2, std::meta::token_sequence));
