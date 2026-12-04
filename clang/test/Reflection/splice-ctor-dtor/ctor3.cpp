// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -fsplice-ctor-dtor -fexperimental-new-constant-interpreter %s -o %t
// RUN: %t
//
// Ported from GCC g++.dg/splice-ctor-dtor/ctor3.C (X5, T7-X5); the dg- directives are replaced by
// Clang's diagnostics, which are on the lines of GCC's.

// X5: constructor templates: deduction and explicit template arguments.

#include <meta>
using namespace std::meta;

struct T
{
  int size, n;
  template <typename U>
  constexpr T (U, int n = 1) : size (sizeof (U)), n (n) {}
  template <typename U, typename V>
  constexpr T (U, V, V) : size (sizeof (U) + sizeof (V)), n (3) {}
  constexpr T (long) : size (-1), n (-1) {}
};

consteval info
ctor_template (info cls, std::size_t nparms)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_constructor_template (m) && !--nparms)
      return m;
  return info ();
}

constexpr info t1 = ctor_template (^^T, 1);
constexpr info t2 = ctor_template (^^T, 2);

static_assert ([:t1:]('a').size == 1);
static_assert ([:t1:](1L).size == sizeof (long));
static_assert (template [:t1:]<char>(65).size == 1);
static_assert (template [:t1:]<char>(65, 4).n == 4);
static_assert (template [:t2:]<char>('a', 1, 2).size == 1 + sizeof (int));
static_assert (template [:t2:]<char, short>('a', 1, 2).size == 1 + sizeof (short));
static_assert ([:t2:]('a', 1, 2).n == 3);
static_assert ([:t1:]{'a'}.size == 1);

int
main ()
{
  T a = [:t1:]('a', 9);
  if (a.size != 1 || a.n != 9)
    __builtin_abort ();
  auto b = template [:t1:]<short>(1);
  if (b.size != sizeof (short))
    __builtin_abort ();
  T c = [:t2:](1.0, 'a', 'b');
  if (c.size != sizeof (double) + 1)
    __builtin_abort ();
}
