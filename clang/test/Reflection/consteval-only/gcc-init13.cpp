// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -emit-llvm -o /dev/null \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init13.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.
// expected-no-diagnostics




using info = decltype(^^::);

constexpr info A {};
constexpr info B = ^^::;
inline constexpr info C = ^^::;

template<typename T>
struct S {
  static constexpr info B {^^T};

  void wow () {
    constexpr info D {^^T};
  }
};

consteval void
foo ()
{
  info A = ^^::;
  constexpr info B = ^^::;
}

constexpr void
bar ()
{
  constexpr info A = ^^::;
  static constexpr info B = ^^::;
}

constexpr void
tux ()
{
  if consteval {
    constexpr info A = ^^::;
    static constexpr info B = ^^::;
  }
}

void
qux ()
{
  constexpr info A {};
  constexpr info B = ^^::;
  static constexpr info C = ^^::;
  foo ();
  consteval { bar (); }
  consteval { tux (); }
  tux ();
  bar ();
}

template struct S<int>;
