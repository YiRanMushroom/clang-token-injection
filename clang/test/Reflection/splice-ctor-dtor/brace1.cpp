// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -fsplice-ctor-dtor -fexperimental-new-constant-interpreter %s -o %t
// RUN: %t
//
// Ported from GCC g++.dg/splice-ctor-dtor/brace1.C (X5, T7-X5); the dg- directives are replaced by
// Clang's diagnostics, which are on the lines of GCC's.

// X5: [:ctor:]{args} is direct-list-initialization, except that the
// constructor is the spliced one.

#include <meta>
#include <initializer_list>
using namespace std::meta;

int order[8], norder;
int note (int i) { order[norder++] = i; return i; }

struct S
{
  int a, b, c;
  S (int a, int b, int c = 9) : a (a), b (b), c (c) {}
  S (const S &) = delete;
};

struct L
{
  int n, sum, which;
  constexpr L (std::initializer_list<int> l, int extra = 0)
    : n (l.size ()), sum (extra), which (0)
  { for (int i : l) sum += i; }
  constexpr L (int a, int b) : n (2), sum (a + b), which (1) {}
  constexpr L (int a, int b, int c) : n (3), sum (a + b + c), which (2) {}
};

struct Agg { int a, b; };
struct D { int a; D () = default; constexpr D (int a) : a (a) {} };

consteval info
ctor (info cls, std::size_t n)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_constructor (m) && is_user_provided (m)
	&& parameters_of (m).size () == n)
      return m;
  return info ();
}
consteval info
special (info cls, bool (*pred) (info))
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (pred (m))
      return m;
  return info ();
}

constexpr info s3 = ctor (^^S, 3);
// The first two-parameter constructor of L is the initializer_list one.
constexpr info l_il = ctor (^^L, 2);
constexpr info l_3 = ctor (^^L, 3);

// The initializer_list constructor takes the list, as L{1, 2, 3} does.
static_assert ([:l_il:]{1, 2, 3}.n == 3);
static_assert ([:l_il:]{1, 2, 3}.sum == 6);
static_assert ([:l_il:]{1, 2}.which == 0);
static_assert ([:l_il:]{1, 2, 3, 4, 5}.n == 5);
static_assert ([:l_il:]{7}.n == 1);
// A nested list is the first argument; the rest are arguments.
static_assert ([:l_il:]{{1, 2, 3}, 10}.sum == 16);
static_assert ([:l_il:]({1, 2, 3}, 10).sum == 16);
// Any other constructor takes the elements, even when the class has an
// initializer_list constructor that L{1, 2, 3} would prefer.
static_assert (L{1, 2, 3}.which == 0);
static_assert ([:l_3:]{1, 2, 3}.which == 2);
static_assert ([:l_3:](1, 2, 3).which == 2);

// An empty list with a default constructor: value-initialization.
static_assert ([:special (^^D, is_default_constructor):]{}.a == 0);
static_assert ([:special (^^Agg, is_default_constructor):]{}.b == 0);
// An aggregate: still the spliced constructor, not aggregate initialization.
constexpr Agg agg = { 1, 2 };
static_assert ([:special (^^Agg, is_copy_constructor):]{agg}.b == 2);

template <typename T>
constexpr int
tmpl (T t)
{
  return [:l_il:]{t, t, t}.sum + [:l_3:]{t, t, t}.which + [:l_il:]{1, 2}.n;
}
static_assert (tmpl (2) == 6 + 2 + 2);

int
main ()
{
  // Strict left-to-right evaluation of the elements.
  S x = [:s3:]{note (1), note (2), note (3)};
  if (x.a != 1 || x.b != 2 || x.c != 3)
    __builtin_abort ();
  if (norder != 3 || order[0] != 1 || order[1] != 2 || order[2] != 3)
    __builtin_abort ();
  norder = 0;
  auto y = [:s3:]{note (5), note (4)};
  if (y.a != 5 || y.b != 4 || y.c != 9)
    __builtin_abort ();
  if (norder != 2 || order[0] != 5 || order[1] != 4)
    __builtin_abort ();
  norder = 0;
  int i = 0;
  S z = [:s3:]{i++, i++, i++};
  if (z.a != 0 || z.b != 1 || z.c != 2)
    __builtin_abort ();
  L l = [:l_il:]{note (3), note (2), note (1)};
  if (l.n != 3 || l.sum != 6 || order[0] != 3 || order[1] != 2 || order[2] != 1)
    __builtin_abort ();
  if (tmpl (short (1)) != 3 + 2 + 2)
    __builtin_abort ();
}
