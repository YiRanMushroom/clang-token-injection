// recon/spec/behavior.md 3.7, example 2: where the macro is looked up: a dependent expression is looked up as a
// dependent function call (the definition, and the argument types at the instantiation); a call that does not
// depend on a template parameter must find its macro at the definition.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

// Added: the implementations.
consteval seq show_int(seq, seq) { return ^^{ 1 }; }
consteval seq show_pt2(seq, seq) { return ^^{ 2 }; }

consteval show!(int) = show_int;         // before the template

template <class T>
void dump(T t) { show!(t); }             // a dependent expression: show!(int) has a typed parameter

struct Pt2 { int x; };
consteval show!(Pt2) = show_pt2;         // after the template, in Pt2's namespace

void h() {
  dump(1);          // show!(int)
  dump(Pt2{2});     // show!(Pt2): found through the argument's type at the instantiation
}

template <class T> void bad() { later!(1); }   // expected-error {{later!}}

// Added: which macro each call uses.
template <class T> constexpr int dump_value(T t) { return show!(t); }
static_assert(dump_value(1) == 1);
static_assert(dump_value(Pt2{2}) == 2);
