// recon/spec/behavior.md 3.1, example 4: the inserted tokens need not be complete: begin_decl!(k) 5; reads as int k = 5;.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval seq begin_decl_impl(seq, seq name) { return ^^{ int \(name) = }; }
consteval begin_decl!(...) = begin_decl_impl;

// Changed for the check: constexpr int f() returning k, instead of void f().
constexpr int f() {
  begin_decl!(k) 5;        // reads as:  int k = 5;
  static_assert(__is_same(decltype(k), int));
  k++;                     // OK: k was declared by the line above
  return k;
}
static_assert(f() == 6);
