// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
//
// Spec 3.2, 3.4a: a receiver declared 'this ...' accepts any receiver and does
// not rank it; the implementation receives its tokens. @std::meta::macro's
// receiver form is 'name!(this ..., ...)'. The receiver is still read as an
// expression before the '.', and its type is used for argument-dependent
// lookup.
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

// A written type after 'this ...' is not implemented.
consteval seq bad_impl(seq, seq) { return ^^{ 0 }; }
consteval bad!(this ..., int) = bad_impl;   // expected-error {{a position with a written type after the receiver 'this ...' is not implemented}}
