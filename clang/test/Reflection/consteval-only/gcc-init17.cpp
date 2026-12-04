// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -emit-llvm -o /dev/null \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init17.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.
// expected-no-diagnostics




using info = decltype(^^int);

consteval int
foo (info i)
{
  return 42;
}

consteval info
bar ()
{
  return __extension__ ({ constexpr auto a = ^^int; a; });
}

struct S {
  info i;
};

void
g ()
{
  __extension__ constexpr int i = foo (({ constexpr auto a = ^^int; a; }));
  __extension__ static constexpr info r = ({ constexpr auto a = ^^int; a; });
  constexpr info o = bar ();
  __extension__ constexpr auto sz = sizeof (({ constexpr auto a = ^^int; a; }));
  __extension__ constexpr S s{({ constexpr auto a = ^^int; a; })};
}
