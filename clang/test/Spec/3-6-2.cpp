// recon/spec/behavior.md 3.6, example 2: an operator macro is declared at namespace scope or as a friend; in a class without friend it is an error.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: the two implementations.
consteval seq sub_v(seq l, seq r) { return ^^{ ((\(l)).v - (\(r)).v) }; }
consteval seq mul_v(seq l, seq r) { return ^^{ 0 }; }

struct V {
  int v;
  friend consteval operator-(const V&, const V&) = sub_v;   // found for  a - b
  consteval operator*(V) = mul_v;                           // expected-error {{operator macro 'operator*' declared in a class must be a friend}}
};

// Added: a and b.
constexpr V a{7}, b{2};
static_assert(a - b == 5);
