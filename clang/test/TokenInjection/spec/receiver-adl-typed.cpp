// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
//
// Spec 3.5 (review [3.3]): the receiver of r.name!(...) is read before the
// call, so the candidates argument-dependent lookup finds through it are
// known before any other argument is looked at; a position that only such a
// candidate has a type for is analyzed like any typed position. The
// namespaces of the other arguments add no candidates.
#include <meta>
using seq = std::meta::token_sequence;

namespace lib {
struct P { int v; };
consteval seq at_int(seq r, seq) { return ^^{ (\(r)).v + 1 }; }
consteval seq at_dbl(seq r, seq) { return ^^{ (\(r)).v + 2 }; }
consteval at!(this const P &, int) = at_int;
consteval at!(this const P &, double) = at_dbl;
} // namespace lib

constexpr lib::P p{10};
static_assert(p.at!(1) == 11 && p.at!(1.5) == 12);

// The visible candidate has no position after the receiver; the one found
// through the receiver has a type there, so the argument is analyzed.
namespace lib {
consteval tw!(this const P &, int) = at_int;
}
consteval seq zero_impl(seq, seq) { return ^^{ 0 }; }
consteval tw!(this const int &) = zero_impl;
static_assert(p.tw!(1) == 11);

// A friend found through the receiver's class.
struct Q {
  int v;
  friend consteval pick!(this const Q &, int) = lib::at_int;
  friend consteval pick!(this const Q &, double) = lib::at_dbl;
};
constexpr Q q{20};
static_assert(q.pick!(1) == 21 && q.pick!(1.5) == 22);

// An argument's namespace brings nothing.
namespace other {
struct A {};
consteval only!(this const lib::P &, A) = lib::at_int;
} // namespace other
constexpr int bad = p.only!(other::A{}); // expected-error {{there is no macro 'only!'}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
