// Converted from gcc/testsuite/g++.dg/token-injection/shadow-new-template.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// Hiding marker in templates: function templates (dependent types, typename-dependent declarations `typename T::type *new p'), generic lambdas and structured bindings keep their bindings through instantiation; two distinct objects per instantiation

#define CHECK(c) do { if (!(c)) __builtin_abort (); } while (0)

struct Box
{
  using type = int;
  int vals[3] = { 4, 5, 6 };
};

template<typename T>
T
twice (T v)
{
  T new v = v + v;		// hides the parameter
  T *first = &v;
  T new v = v + 1;
  CHECK (first != &v && *first + 1 == v);
  return v;
}

template<typename B>
int
dep (B b)
{
  typename B::type *p = b.vals;
  typename B::type *new p = p + 1;	// a declaration: B::type is a type
  typename B::type new x = *p;
  {
    auto new x = x * 10;
    CHECK (x == 50);
  }
  return x;
}

template<typename T>
struct Pair { T first, second; };

template<typename T>
T
bindings (T a)
{
  auto [new a, b] = Pair<T> { a + 1, a + 2 };	// both read the parameter
  return a * 100 + b;
}

template<int N>
int
nontype ()
{
  int v = N;
  int new v = v * 2;
  return v;
}

int
main ()
{
  CHECK (twice (3) == 7);
  CHECK (twice (1.5) == 4.0);
  CHECK (dep (Box {}) == 5);
  CHECK (bindings (1) == 203);
  CHECK (nontype<21> () == 42);

  auto gl = [] (auto v) {
    auto new v = v * 3;
    {
      decltype (v) new v = v + 1;
      return v;
    }
  };
  CHECK (gl (2) == 7);
  CHECK (gl (2L) == 7L);

  int outer = 5;
  auto cap = [&] (auto k) {
    auto new outer = outer + k;	// the captured outer
    return outer;
  };
  CHECK (cap (1) == 6 && outer == 5);
}
