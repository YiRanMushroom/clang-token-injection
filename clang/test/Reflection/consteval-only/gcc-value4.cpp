// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/value4.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.

// PR c++/125820
// P4101R1, Consteval-only Values for C++26



using info = decltype(^^::);

struct V { int a, b, c; };
constexpr info varr[] = { ^^V::a, ^^V::b, ^^V::c };
constexpr const info *p = varr;
static_assert (p[0] == ^^V::a);
static_assert (p[1] == ^^V::b);
static_assert (p[2] == ^^V::c);
static_assert (varr[0] == ^^V::a);

constexpr info arr[] = { ^^int, ^^double }; // expected-note {{'arr' is an immediate variable: its value has a consteval-only constituent}}
auto q = &arr[0]; // expected-error {{'q' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer into the immediate object 'arr' is a consteval-only value}}

void
fn ()
{
  auto r = arr; // expected-error {{'r' is initialized with a consteval-only value but is not declared constexpr}}
  (void) r;
}
