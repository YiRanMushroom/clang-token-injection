// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -fsplice-ctor-dtor -fexperimental-new-constant-interpreter %s -o %t
// RUN: %t
//
// Ported from GCC g++.dg/splice-ctor-dtor/new3.C (X5, T7-X5); the dg- directives are replaced by
// Clang's diagnostics, which are on the lines of GCC's.

// X5: new [:ctor:] in templates: a dependent splice that turns out to be
// a constructor, dependent arguments after a non-dependent splice, and a
// constructor template with template arguments.

#include <meta>
#include <new>
using namespace std::meta;

int last;

struct S
{
  int a, b;
  constexpr S (int a, int b) : a (a), b (b) { last = 1; }
  constexpr S (long a, long b) : a (a * 10), b (b * 10) { last = 2; }
  template <typename U>
  constexpr S (U, int n) : a (sizeof (U)), b (n) { last = 3; }
  S (const S &) = delete;
};

consteval info
ctor (info cls, info p0)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_constructor (m) && !is_template (m) && !is_deleted (m)
	&& type_of (parameters_of (m)[0]) == p0)
      return m;
  return info ();
}
consteval info
ctor_template (info cls)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_constructor_template (m))
      return m;
  return info ();
}

constexpr info s_ii = ctor (^^S, ^^int);
constexpr info s_ll = ctor (^^S, ^^long);
constexpr info s_t = ctor_template (^^S);

template <info C> auto *make () { return new [:C:](1, 2); }
template <info C> auto *make_list () { return new [:C:]{1, 2}; }
template <info C, typename... A>
auto *make_at (void *buf, A... a) { return ::new (buf) [:C:](a...); }
template <typename T> S *dep_args (T t) { return new [:s_ll:](t, t); }
template <typename T> S *dep_targs () { return new [:s_t:]<T>(T (), 5); }
template <info C, typename T> auto *dep_both () { return new [:C:]<T>(T (), 6); }

int
main ()
{
  S *p = make<s_ll> ();
  if (last != 2 || p->a != 10 || p->b != 20)
    __builtin_abort ();
  delete p;
  p = make<s_ii> ();
  if (last != 1 || p->a != 1 || p->b != 2)
    __builtin_abort ();
  delete p;
  p = make_list<s_ll> ();
  if (last != 2 || p->a != 10)
    __builtin_abort ();
  delete p;

  alignas (S) unsigned char buf[sizeof (S)];
  p = make_at<s_ll> (buf, 3, 4);
  if (last != 2 || (void *) p != buf || p->a != 30)
    __builtin_abort ();

  p = dep_args (3);
  if (last != 2 || p->a != 30)
    __builtin_abort ();
  delete p;

  p = new [:s_t:]<char>(65, 9);
  if (last != 3 || p->a != 1 || p->b != 9)
    __builtin_abort ();
  delete p;
  p = dep_targs<double> ();
  if (last != 3 || p->a != sizeof (double) || p->b != 5)
    __builtin_abort ();
  delete p;
  p = dep_both<s_t, short> ();
  if (last != 3 || p->a != sizeof (short) || p->b != 6)
    __builtin_abort ();
  delete p;
}
