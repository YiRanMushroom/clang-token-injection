// recon/spec/archive/behavior-restrictive.md 3a.5 by default (P3294 8f502da; formerly behavior.md 3.7 example 2):
// where the macro is looked up: a dependent expression is looked up with the macros found at the definition and,
// for the receiver form, those found through the receiver's type at the instantiation; written show!(t), only
// those visible at the definition; a call that does not depend on a template parameter must find its macro at
// the definition.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

// Added: the implementations.
consteval seq show_int(seq, seq) { return ^^{ 1 }; }
consteval seq show_pt2(seq, seq) { return ^^{ 2 }; }

consteval show!(this int) = show_int;    // before the template

template <class T>
void dump(T t) { t.show!(); }            // expected-error {{call to macro 'show!' cannot be expanded where the choice of the macro depends on a template parameter}} (P3294 bb3efe0, ac68cc4: by default a typed receiver may not meet a dependent one)

namespace geo {
  struct Pt2 { int x; };
  consteval show!(this Pt2) = show_pt2;  // after the template, in Pt2's namespace
}

void h() {
  dump(1);            // show!(this int)
  dump(geo::Pt2{2});  // show!(this geo::Pt2): found through the receiver's type at the instantiation
}

template <class T> void bad() { later!(1); }   // expected-error {{later!}}

// Added: which macro each call uses; written show!(t), the call sees only the macros visible at the definition.
template <class T> constexpr int dump_value(T t) { return t.show!(); }   // expected-error {{call to macro 'show!' cannot be expanded where the choice of the macro depends on a template parameter}}
consteval seq plain_int(seq, seq) { return ^^{ 1 }; }
consteval plain!(int) = plain_int;
template <class T> constexpr int plain_value(T t) { return plain!(t); }   // expected-error {{call to macro 'plain!' cannot be expanded where the choice of the macro depends on a template parameter}}
namespace geo { consteval seq plain_pt2(seq, seq) { return ^^{ 2 }; } consteval plain!(Pt2) = plain_pt2; }

