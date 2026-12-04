// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/value2.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.
// constexpr variables pointing to an immediate function are valid (P4101R1,
// user decision 2026-12-04; GCC still rejects them, dg-bogus xfail).

// PR c++/125820
// P4101R1, Consteval-only Values for C++26



using info = decltype(^^::);

// [expr.const.const]

consteval int plus1(int x) { return x + 1; }
template <auto V> struct C { };

auto a = plus1; // expected-error {{'a' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer to the immediate function 'plus1' is a consteval-only value}}
constexpr auto b = plus1;
auto c = C<plus1>(); // OK

auto d = ^^int; // expected-error {{'d' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a reflection is a consteval-only value}}
auto e = C<^^char>(); // OK

// [expr.const.imm]

consteval info refl() { return ^^int; }
template <auto F>
constexpr void ex() {
  auto x = F();
}
auto p = &ex<refl>; // expected-error {{'p' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer to the immediate function 'ex<&refl>' is a consteval-only value}}

consteval int id(int x) { return x; }
template <auto F>
constexpr auto apply_to(int i) { return F(i); }
auto q = &apply_to<id>; // expected-error {{'q' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer to the immediate function 'apply_to<&id>' is a consteval-only value}}
