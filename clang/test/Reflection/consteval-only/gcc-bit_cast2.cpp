// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/bit_cast2.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.

// PR c++/125820
// P4101R1, Consteval-only Values for C++26



using info = decltype(^^::);

struct S { info i; }; // expected-note {{invalid type 'info' (aka 'std::meta::info') is a member of 'S'}}

// These are non-constant under https://eel.is/c++draft/bit.cast#2 and
// https://eel.is/c++draft/expr.const#core-1.2
constexpr auto x = __builtin_bit_cast (unsigned long, ^^int); // expected-error {{constexpr variable 'x' must be initialized by a constant expression}} // expected-note {{bit_cast from a std::meta::info type is not allowed in a constant expression}}
constexpr auto y = __builtin_bit_cast (decltype(^^int), 0UL); // expected-error {{constexpr variable 'y' must be initialized by a constant expression}}
constexpr auto w = __builtin_bit_cast (S, 0UL); // expected-error {{constexpr variable 'w' must be initialized by a constant expression}} // expected-note {{bit_cast to a std::meta::info type is not allowed in a constant expression}}
// TODO: CWG 3217. Run-time treatment of std::meta::info types
info z = __builtin_bit_cast (decltype(^^int), 0xdeadbeefUL);
