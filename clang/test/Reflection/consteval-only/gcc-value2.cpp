// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/value2.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.
// constexpr variables pointing to an immediate function: P4101R1 calls them
// valid, GCC rejects them (dg-bogus xfail) and so does Clang (R11-VAR).

// PR c++/125820
// P4101R1, Consteval-only Values for C++26



using info = decltype(^^::);

// [expr.const.const]

consteval int plus1(int x) { return x + 1; } // expected-note {{declared here}} // expected-note {{declared here}}
template <auto V> struct C { };

auto a = plus1; // expected-error {{cannot take address of consteval function 'plus1' outside of an immediate invocation}}
constexpr auto b = plus1; // expected-error {{constexpr variable 'b' must be initialized by a constant expression}} // expected-note {{pointer to a consteval declaration is not a constant expression}}
auto c = C<plus1>(); // OK

auto d = ^^int; // expected-error {{'d' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a reflection is a consteval-only value}}
auto e = C<^^char>(); // OK

// [expr.const.imm]

consteval info refl() { return ^^int; }
template <auto F>
constexpr void ex() { // expected-note {{declared here}}
  auto x = F();
}
auto p = &ex<refl>; // expected-error {{cannot take address of immediate function 'ex<&refl>' outside of an immediate invocation}}

consteval int id(int x) { return x; }
template <auto F>
constexpr auto apply_to(int i) { return F(i); } // expected-note {{declared here}}
auto q = &apply_to<id>; // expected-error {{cannot take address of immediate function 'apply_to<&id>' outside of an immediate invocation}}
