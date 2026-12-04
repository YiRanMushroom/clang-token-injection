// Converted from gcc/testsuite/g++.dg/token-injection/stmtexpr-value.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// Block expressions under -ftoken-injection: no pedantic diagnostic; the value is the last expression statement as a prvalue after decay (also for a single statement naming an lvalue, which GNU C++ left an lvalue), otherwise void; block scope; usable in template-argument lists inside a function body

#include <type_traits>

#define CHECK(c) do { if (!(c)) __builtin_abort (); } while (0)

template<int N> struct I { static constexpr int value = N; };

struct B { int bf : 3; };

template<typename T>
auto
dep (T t)
{
  using R = decltype (({ t; }));
  static_assert (!std::is_reference_v<R>);
  return ({ T u = t; u + 1; });
}

int arr[3] = { 1, 2, 3 };
int fn ();

int
main ()
{
  int a = 1;
  using T1 = decltype (({ a; }));
  static_assert (std::is_same_v<T1, int>);
  using T2 = decltype (({ int t = 0; a + t; }));
  static_assert (std::is_same_v<T2, int>);
  using T3 = decltype (({ arr; }));
  static_assert (std::is_same_v<T3, int *>);
  using T4 = decltype (({ int t = 0; (void) t; }));
  static_assert (std::is_same_v<T4, void>);
  using T5 = decltype (({ ; }));
  static_assert (std::is_same_v<T5, void>);
  static_assert (std::is_same_v<decltype (({ fn; })), int (*) ()>);
  B b { 2 };
  static_assert (std::is_same_v<decltype (({ b.bf; })), int>);
  int v = ({ int a = 41; a + 1; });	// own block scope
  CHECK (v == 42 && a == 1);
  CHECK (I<({ int n = 3; n * 2; })>::value == 6);
  CHECK (dep (4) == 5);
  return 0;
}
