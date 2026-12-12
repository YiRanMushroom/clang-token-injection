// recon/spec/behavior.md 3.7, example 2: the macro must be visible where the template is defined; no second lookup.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq show_int(seq, seq) { return ^^{ 1 }; }
consteval seq show_pt2(seq, seq) { return ^^{ 2 }; }
consteval show!(int) = show_int;         // before the template

template <class T>
void dump(T t) { show!(t); }             // expected-error {{show!}}

struct Pt2 { int x; };
consteval show!(Pt2) = show_pt2;         // after the template: never found from dump

void h() {
  dump(1);          // show!(int)
  dump(Pt2{2});     // error (reported at the call in dump): no show! visible where dump is defined accepts a Pt2
}

// Added: which macro dump(1) uses, and that the later one is found outside of the template.
template <class T> constexpr int dump_value(T t) { return show!(t); }
static_assert(dump_value(1) == 1);
static_assert(show!(Pt2{2}) == 2);
