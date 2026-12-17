// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// Spec 3.5: a macro may be declared in a block scope, which hides one of an
// enclosing scope; it is not found outside the block (review M14).

#include <meta>
using seq = std::meta::token_sequence;

consteval seq one(seq, seq) { return ^^{ 1 }; }
consteval seq two(seq, seq) { return ^^{ 2 }; }
consteval seq plus_ten(seq a, seq b) { return ^^{ ((\(a)).v + (\(b)).v + 10) }; }
consteval seq count_impl(seq, seq) { return ^^{ 3 }; }

consteval m!(int) = one;

constexpr int inner() {
  consteval m!(int) = two;
  return m!(0);
}
static_assert(inner() == 2);
static_assert(m!(0) == 1);

struct A { int v; };
constexpr int op() {
  consteval operator%(A, A) = plus_ten;
  return A{1} % A{2};
}
static_assert(op() == 13);

constexpr int plain() {
  consteval THREE(...) = count_impl;
  return THREE;
}
static_assert(plain() == 3);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
