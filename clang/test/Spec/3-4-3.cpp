// recon/spec/behavior.md 3.4, example 3: a first parameter marked this declares the receiver form, callable only as obj.name!(...).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

struct Ann { int v; };
consteval seq ann_value(seq r, seq) { return ^^{ (\(r)).v }; }
consteval value!(this const Ann& self) = ann_value;

Ann an{3};
int x1 = an.value!();    // OK: reads as (an).v
int x2 = value!(an);     // expected-error {{'value!' is declared only for calls with a receiver}}

// Added: the same call on a constant, for its value.
constexpr Ann can{3};
constexpr int cx1 = can.value!();
static_assert(cx1 == 3 && cx1 == (can).v);
