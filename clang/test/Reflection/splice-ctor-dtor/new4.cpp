// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -fsplice-ctor-dtor -fexperimental-new-constant-interpreter %s -o %t
// RUN: %t
//
// Ported from GCC g++.dg/splice-ctor-dtor/new4.C (X5, T7-X5); the dg- directives are replaced by
// Clang's diagnostics, which are on the lines of GCC's.

// X5: new [:ctor:][n]: every element is initialized by the spliced
// constructor, which has no parameters.

#include <meta>
#include <new>
#include <cstdio>
#include <cstring>
using namespace std::meta;

char trace[512];
void
note (const char *s)
{
  if (trace[0])
    std::strcat (trace, ";");
  std::strcat (trace, s);
}

void
check (const char *want)
{
  std::printf ("%s\n", trace);
  if (std::strcmp (trace, want))
    {
      std::printf ("  expected %s\n", want);
      __builtin_abort ();
    }
  trace[0] = 0;
}

// T() and T(int = 5) are both default constructors: new T[n] would be
// ambiguous.
struct T
{
  int id;
  static int next;
  T () : id (next++) { char b[16]; std::snprintf (b, sizeof b, "T()#%d", id); note (b); }
  T (int v = 5) : id (v) { note ("T(int=5)"); }
  ~T () { char b[16]; std::snprintf (b, sizeof b, "~T#%d", id); note (b); }
};
int T::next;

// Allocation functions of the class are used.
struct P
{
  int v;
  P () : v (1) { note ("P()"); }
  static void *operator new[] (std::size_t n) { note ("P::new[]"); return ::operator new[] (n); }
  static void operator delete[] (void *p) { note ("P::delete[]"); ::operator delete[] (p); }
};

// Implicit default constructor: value-initialization, as [:c:]().
struct Z { int a, b; };

consteval info
ctor0 (info cls)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_constructor (m) && parameters_of (m).empty ())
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

constexpr info t0 = ctor0 (^^T);
constexpr info p0 = ctor0 (^^P);
constexpr info z0 = ctor0 (^^Z);

template <info C> auto *make_arr (int n) { return new [:C:][n]; }
template <typename N> T *dep_n (N n) { return ::new [:t0:][n]; }

int
main (int argc, char **)
{
  int n = argc + 2;	// 3, not a constant
  T *p = new [:t0:][n];
  check ("T()#0;T()#1;T()#2");
  if (p[0].id != 0 || p[2].id != 2)
    __builtin_abort ();
  delete[] p;
  check ("~T#2;~T#1;~T#0");

  // Placement array new into a buffer, destroyed with destructor splices.
  alignas (T) unsigned char buf[3 * sizeof (T)];
  p = new (buf) [:t0:][3];
  check ("T()#3;T()#4;T()#5");
  if ((void *) p != buf)
    __builtin_abort ();
  for (int i = 0; i < 3; ++i)
    p[i].[:dtor (^^T):]();
  check ("~T#3;~T#4;~T#5");

  P *q = new [:p0:][2];
  check ("P::new[];P();P()");
  delete[] q;
  check ("P::delete[]");
  q = ::new [:p0:][1];
  check ("P()");
  ::delete[] q;
  check ("");

  Z *z = new [:z0:][n];
  if (z[0].a != 0 || z[2].b != 0)
    __builtin_abort ();
  delete[] z;

  p = make_arr<t0> (2);
  check ("T()#6;T()#7");
  delete[] p;
  check ("~T#7;~T#6");
  p = dep_n (1L);
  check ("T()#8");
  ::delete[] p;
  check ("~T#8");
}
