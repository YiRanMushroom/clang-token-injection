// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
//
// Spec 3.2, 3.4a: a receiver declared 'this ...' accepts any receiver and does
// not rank it; the implementation receives its tokens. @std::meta::macro's
// receiver form is 'name!(this ..., ...)'. The receiver is still read as an
// expression before the '.', and its type is used for argument-dependent
// lookup.
// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

struct Pt { int v; };

consteval seq get_impl(seq r, seq) { return ^^{ (\(r)).v }; }
consteval get!(this ..., ...) = get_impl;
constexpr Pt p{4};
static_assert(p.get!() == 4);

// Any receiver, any arguments.
consteval seq add_impl(seq r, seq a) { return ^^{ (\(r)) + (\(a)) }; }
consteval add!(this ..., ...) = add_impl;
static_assert((3).add!(4) == 7);
constexpr int k = 5;
static_assert(k.add!(1) == 6);

// @std::meta::macro declares both forms.
@std::meta::macro consteval seq decl_from(seq r, seq name) {
  return ^^{ int \(name) = (\(r)).v; };
}
int g() {
  Pt q{9};
  q.decl_from!(z);
  return z;
}
@std::meta::macro consteval seq twice(seq r, seq a) {
  return ^^{ (\(r) \(a)) * 2 };   // one of them is empty
}
static_assert(twice!(3) == 6 && (4).twice!() == 8);

// A position with a written type after 'this ...': the receiver is still
// any receiver, unranked; the typed position chooses.
consteval seq at_impl(seq r, seq a) { return ^^{ (\(r)).v + \(a) }; }
consteval at!(this ..., int) = at_impl;
static_assert(p.at!(1) == 5);
static_assert((Pt{2}).at!(3) == 5);

consteval seq one_impl(seq, seq) { return ^^{ 1 }; }
consteval seq two_impl(seq, seq) { return ^^{ 2 }; }
consteval sel!(this ..., int) = one_impl;
consteval sel!(this const Pt &, long) = two_impl;
constexpr int sel_int() { Pt q{1}; return q.sel!(1); }
// Ranked, the receiver q would bind better to the 'this ...' declaration's
// parameter than to 'const Pt &' and the call would be ambiguous; unranked,
// the long argument chooses.
constexpr int sel_long() { Pt q{1}; return q.sel!(1L); }
static_assert(sel_int() == 1 && sel_long() == 2);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
