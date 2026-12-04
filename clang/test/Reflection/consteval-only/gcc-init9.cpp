// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init9.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.



// Test returning consteval-only exprs.

using info = decltype(^^int);

info foo ();
constexpr info bar ();
void baz (info);

consteval info
ok1 ()
{
  return ^^int;
}

consteval info
ok2 ()
{
  constexpr info r = ^^int;
  return r;
}

consteval auto
ok3 (info i)
{
  return i;
}

constexpr info
bad1 ()
{
  return ^^int; // expected-error {{consteval-only value outside an immediate function context}}
}

info
bad2 ()
{
  return ^^int; // expected-error {{consteval-only value outside an immediate function context}}
}

constexpr auto
bad3 (info i)
{
  return i;
}

template<info R>
info
bad4 ()
{
  return R;
}
