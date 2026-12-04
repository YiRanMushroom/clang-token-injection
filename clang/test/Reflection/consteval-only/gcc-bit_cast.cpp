// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -Xclang -verify %s
//
// Ported from GCC g++.dg/reflect/bit_cast.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.

// PR c++/124096



#include <bit>

consteval void
f ()
{
  auto a = ^^int;
  auto *b = &a;
  void *c = nullptr;
  (void) std::bit_cast<void *>(b);
  (void) std::bit_cast<decltype(^^int) *>(c);
  __builtin_bit_cast (void *, b);
  __builtin_bit_cast (decltype(^^int) *, c);
}

void
g ()
{
  constexpr static auto a = ^^int;
  constexpr auto *b = &a; // expected-note {{'b' is an immediate variable: its value has a consteval-only constituent}} // expected-note {{'b' is an immediate variable: its value has a consteval-only constituent}}
  void *c = nullptr;
  (void) std::bit_cast<void *>(b); // expected-error {{consteval-only value outside an immediate function context}}
  (void) std::bit_cast<decltype(^^int) *>(c);
  __builtin_bit_cast (void *, b); // expected-error {{consteval-only value outside an immediate function context}}
  __builtin_bit_cast (decltype(^^int) *, c);
}
