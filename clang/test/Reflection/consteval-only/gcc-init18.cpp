// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init18.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.

// PR c++/124770



using info = decltype(^^::);

constexpr inline info v{};
static_assert(v == info{});
extern constexpr inline info v2{};
static_assert(v2 == info{});
constexpr inline info v3;
static_assert(v3 == info{});

extern constexpr inline info v4; // expected-error {{constexpr variable declaration must be a definition}}
