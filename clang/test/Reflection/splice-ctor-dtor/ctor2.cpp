// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -fsplice-ctor-dtor -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Xclang -verify %s
//
// Ported from GCC g++.dg/splice-ctor-dtor/ctor2.C (X5, T7-X5); the dg- directives are replaced by
// Clang's diagnostics, which are on the lines of GCC's.

// X5: constructor splices in constant expressions.

#include <meta>
using namespace std::meta;

struct P
{
  int x, y;
  constexpr P (int x, int y = 5) : x (x), y (y) {}
  constexpr explicit P (int x, int y, int z) : x (x + y + z), y (0) {}
  P (const P &) = delete;
};

consteval info
ctor (info cls, std::size_t n)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_constructor (m) && parameters_of (m).size () == n
	&& is_user_provided (m))
      return m;
  return info ();
}

constexpr P p = [:ctor (^^P, 2):](1, 2);
static_assert (p.x == 1 && p.y == 2);
constexpr auto q = [:ctor (^^P, 2):](3);
static_assert (q.x == 3 && q.y == 5);
static_assert ([:ctor (^^P, 3):](1, 2, 3).x == 6);
static_assert ([:ctor (^^P, 2):]{4, 6}.y == 6);

constexpr P make (int i) { return [:ctor (^^P, 2):](i, i + 1); }
static_assert (make (4).y == 5);

constexpr int
sum ()
{
  P a = [:ctor (^^P, 2):](1, 2);
  auto b = [:ctor (^^P, 3):](1, 2, 3);
  return a.x + a.y + b.x;
}
static_assert (sum () == 9);

template <int N> struct A { };
A<[:ctor (^^P, 2):](7, 8).x> a7;
A<7> *pa = &a7;

// As T(), an implicit or defaulted default constructor value-initializes.
struct Agg { int a, b; };
struct Dfl { int a; Dfl () = default; constexpr Dfl (int a) : a (a) {} };
consteval info
special (info cls, bool (*pred) (info))
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (pred (m))
      return m;
  return info ();
}
static_assert ([:special (^^Agg, is_default_constructor):]().b == 0);
static_assert ([:special (^^Dfl, is_default_constructor):]().a == 0);
static_assert ([:special (^^Dfl, is_default_constructor):]{}.a == 0);
constexpr Agg agg = { 1, 2 };
static_assert ([:special (^^Agg, is_copy_constructor):](agg).b == 2);
static_assert ([:special (^^Agg, is_move_constructor):](Agg { 3, 4 }).a == 3);

// Class templates, initializer_list and consteval constructors.
template <typename T>
struct W
{
  T t;
  constexpr W (T t) : t (t) {}
};
static_assert ([:ctor (^^W<int>, 1):](3).t == 3);
template <typename T>
constexpr T
unwrap (T t)
{
  return [:ctor (^^W<T>, 1):](t).t;
}
static_assert (unwrap (5L) == 5);

struct L
{
  int n;
  constexpr L (std::initializer_list<int> l) : n (l.size ()) {}
};
static_assert ([:ctor (^^L, 1):]({1, 2, 3}).n == 3);
static_assert ([:ctor (^^L, 1):]{1, 2, 3}.n == 3);

struct I
{
  int n;
  consteval I (int n) : n (n) {}
};
int in = [:ctor (^^I, 1):](3).n;
static_assert ([:ctor (^^I, 1):](4).n == 4);

struct NC
{
  int v;
  constexpr NC () : v (0) {}
  NC (int v) : v (v) {} // expected-note {{declared here}}
};
constexpr NC nc = [:ctor (^^NC, 1):](1); // expected-error {{constexpr variable 'nc' must be initialized by a constant expression}} // expected-note {{non-constexpr constructor 'NC' cannot be used in a constant expression}}
