// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -emit-llvm -o /dev/null \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init14.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.
// expected-no-diagnostics




template<typename T>
struct S {
  static constexpr auto s = ^^T;
  void foo () { constexpr auto s = ^^T; }
};
template struct S<int>;

constexpr void
bud ()
{
  if consteval { static constexpr auto a = ^^::; }
}
auto bar () { return &bud; }
