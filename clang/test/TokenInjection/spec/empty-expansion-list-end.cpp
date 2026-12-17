// O4 (spec 3.1, "a call may stand anywhere"): a call that brings nothing
// before a closing bracket is as if it were not there, after a label, a case
// or a default label, in an initializer list and in an enumerator list; a
// call may bring enumerators.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
#include <meta>
using seq = std::meta::token_sequence;
consteval seq none_impl(seq, seq) { return ^^{ }; }
consteval nothing!(...) = none_impl;
consteval seq id_impl(seq, seq a) { return a; }
consteval id!(...) = id_impl;

void labels(int k) {
lbl: nothing!()
}
int cases(int k) {
  switch (k) {
  case 1: nothing!()
  }
  switch (k) {
  default: nothing!()
  }
  return 0;
}

struct P { int x, y; };
constexpr P p = { 1, 2, nothing!() };
static_assert(p.y == 2);
constexpr P q = { nothing!() };
static_assert(q.x == 0);
constexpr P r = { 1, id!(5) };
static_assert(r.y == 5);

enum E { A, nothing!() };
enum F { id!(B) };
static_assert(B == 0);
enum G { id!(C = 3), D, nothing!() };
static_assert(D == 4);
enum H { H0, nosuch!() }; // expected-error {{there is no macro 'nosuch!'}}
static_assert(H0 == 0);
