// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// Operands of ^^ that the GCC fork accepts or rejects (g++.dg/reflect
// pr123612, error13, expr7, error6, expr17).

using info = decltype(^^int);

// A block-scope extern declaration has no reflection of its own.
int a;
int foo(int x, int y, int z = 42);
consteval info bar() {
  extern int a;
  return ^^a; // expected-error {{cannot take the reflection of a block-scope extern 'a'}}
}
consteval info baz() {
  extern int foo(int x, int y = 5, int z = 16);
  return ^^foo; // expected-error {{cannot take the reflection of a block-scope extern 'foo'}}
}
static_assert(^^a != ^^foo);

// A using-enum-declaration is equivalent to using-declarations ([enum.udecl]):
// a name it introduced is not reflected (GCC divergence: GCC accepts, expr7).
enum class Color { R, G };
struct S { using enum Color; }; // #uenum
constexpr info re = ^^S::R; // expected-error {{cannot reflect a name found through a using-declaration}}
                            // expected-note@#uenum {{using declaration}}
static_assert(S::R == Color::R);

// A function template found through a using-declaration is not reflected.
namespace Inner {
template <int N> constexpr int tfn() { return N; }
constexpr int fn() { return 1; }
} // namespace Inner
namespace NS {
using Inner::tfn; // #utfn
using Inner::fn;  // #ufn
} // namespace NS
constexpr info r1 = ^^NS::tfn; // expected-error {{cannot reflect a name found through a using-declaration}}
                               // expected-note@#utfn {{using declaration}}
constexpr info r2 = ^^NS::fn;  // expected-error {{cannot reflect a name found through a using-declaration}}
                               // expected-note@#ufn {{using declaration}}
constexpr info r3 = ^^NS::tfn<1>; // a template-id names the specialization

// A function parameter pack is reflected element by element.
consteval info last(auto &&...xs) {
  info r;
  ((r = ^^xs), ...);
  return r;
}
constexpr info l1 = last(0);
constexpr info l2 = last(0, 1u);
static_assert(l1 != l2);
static_assert(l1 != ^^int);

template <class... Ts> consteval int count(Ts... ts) {
  info rs[] = {^^ts...};
  return sizeof(rs) / sizeof(info);
}
static_assert(count(1, 2, 3) == 3);
