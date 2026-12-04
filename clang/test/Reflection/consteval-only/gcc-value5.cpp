// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/value5.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.

// PR c++/125820
// P4101R1, Consteval-only Values for C++26



using info = decltype(^^::);

struct S
{
  info i;
  int n;
};

constexpr info arr[] = { ^^int, ^^double, ^^char };
constexpr S s = { ^^int, 42 };
constexpr S sarr[2] = { { ^^int, 1 }, { ^^double, 2 } };
constexpr const info *p = arr;

// These check check_out_of_consteval_use which uses a tree walk
// on its expr.  value6.C checks consteval_only_p not used in
// a tree walk.
const void *vp = &p; // expected-error {{'vp' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer into the immediate object 'p' is a consteval-only value}}

const auto p1 = &arr[0]; // expected-error {{'p1' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer into the immediate object 'arr' is a consteval-only value}}
const auto p2 = arr; // expected-error {{'p2' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer into the immediate object 'arr' is a consteval-only value}}
const auto p3 = arr + 1; // expected-error {{'p3' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer into the immediate object 'arr' is a consteval-only value}}
const auto p4 = arr + 3; // expected-error {{'p4' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer into the immediate object 'arr' is a consteval-only value}}
const auto p5 = &s; // expected-error {{'p5' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer into the immediate object 's' is a consteval-only value}}
const auto p6 = &s.i; // expected-error {{'p6' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer into the immediate object 's' is a consteval-only value}}
const auto p7 = &sarr[1]; // expected-error {{'p7' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer into the immediate object 'sarr' is a consteval-only value}}
const auto p8 = &sarr[1].i; // expected-error {{'p8' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer into the immediate object 'sarr' is a consteval-only value}}

struct Holder { const info *p; int n; };
auto h = Holder{ &arr[0], 1 }; // expected-error {{'h' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer into the immediate object 'arr' is a consteval-only value (subobject p)}}

constexpr bool cond = true;
const auto p_cond = cond ? &arr[0] : &arr[1]; // expected-error {{'p_cond' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{a pointer into the immediate object 'arr' is a consteval-only value}}

// Not an error.
auto pdm = &S::i;
