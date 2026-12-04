// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -fsplice-ctor-dtor -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Xclang -verify %s
//
// Ported from GCC g++.dg/splice-ctor-dtor/new2.C (X5, T7-X5); the dg- directives are replaced by
// Clang's diagnostics, which are on the lines of GCC's.
// expected-no-diagnostics

// X5: new [:ctor:] in constant evaluation: constexpr new/delete and
// placement new into storage from std::allocator.

#include <meta>
#include <memory>
#include <new>
using namespace std::meta;

struct C
{
  int a, b;
  constexpr C (int a, int b) : a (a), b (b) {}
  constexpr C (long a, long b) : a (a + 100), b (b + 100) {}
  constexpr C (std::initializer_list<int> l) : a (-1), b (l.size ()) {}
  C (const C &) = delete;
};

consteval info
ctor (info cls, info p0, std::size_t n)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_constructor (m) && !is_template (m) && !is_deleted (m)
	&& parameters_of (m).size () == n
	&& type_of (parameters_of (m)[0]) == p0)
      return m;
  return info ();
}
consteval info
dtor (info cls)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_destructor (m))
      return m;
  return info ();
}

constexpr info c_ii = ctor (^^C, ^^int, 2);
constexpr info c_ll = ctor (^^C, ^^long, 2);

constexpr int
paren ()
{
  C *p = new [:c_ll:](1, 2);
  int r = p->a * 1000 + p->b;
  delete p;
  return r;
}
static_assert (paren () == 101102);

constexpr int
brace ()
{
  C *p = ::new [:c_ll:]{1, 2};
  int r = p->a * 1000 + p->b;
  ::delete p;
  return r;
}
static_assert (brace () == 101102);

constexpr int
placement ()
{
  std::allocator<C> al;
  C *s = al.allocate (1);
  C *p = ::new (static_cast<void *> (s)) [:c_ii:](3, 4);
  int r = p->a * 10 + p->b;
  p->[:dtor (^^C):]();
  p = new (static_cast<void *> (s)) [:c_ll:]{3, 4};
  r = r * 1000 + p->a;
  p->[:dtor (^^C):]();
  al.deallocate (s, 1);
  return r;
}
static_assert (placement () == 34103);

// Array form: K() and K(int = 1) are both default constructors.
struct K
{
  int v;
  constexpr K () : v (7) {}
  constexpr K (int v = 1) : v (v) {}
};

consteval info
ctor0 (info cls)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_constructor (m) && parameters_of (m).empty ())
      return m;
  return info ();
}

constexpr int
array (int n)
{
  K *p = new [:ctor0 (^^K):][n];
  int s = 0;
  for (int i = 0; i < n; ++i)
    s += p[i].v;
  delete[] p;
  return s;
}
static_assert (array (3) == 21);
