// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -fsplice-ctor-dtor -fexperimental-new-constant-interpreter %s -o %t
// RUN: %t
//
// Ported from GCC g++.dg/splice-ctor-dtor/new1.C (X5, T7-X5); the dg- directives are replaced by
// Clang's diagnostics, which are on the lines of GCC's.

// X5: new [:ctor:](args) and new [:ctor:]{args}: the object is
// initialized by exactly the spliced constructor; the allocation is the
// ordinary one for its class.

#include <meta>
#include <new>
#include <initializer_list>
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
int note_i (int i) { char b[8]; std::snprintf (b, sizeof b, "%d", i); note (b); return i; }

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

struct S
{
  int a, b;
  S (int a, int b) : a (a), b (b) { note ("S(int,int)"); }
  S (long a, long b) : a (a * 10), b (b * 10) { note ("S(long,long)"); }
  explicit S (double d) : a (d), b (-1) { note ("S(double)"); }
  S (std::initializer_list<int> l) : a (l.size ()), b (0) { note ("S(il)"); }
  S (const S &) = delete;
  ~S () { note ("~S"); }
};

// A class with its own allocation functions.
struct P
{
  int v;
  P (int v) : v (v) { note ("P(int)"); }
  P (char c) : v (-c) { note ("P(char)"); }
  static void *operator new (std::size_t n)
  { note ("P::new"); return ::operator new (n); }
  static void *operator new (std::size_t n, int tag)
  { note ("P::new(tag)"); note_i (tag); return ::operator new (n); }
  static void operator delete (void *p) { note ("P::delete"); ::operator delete (p); }
  static void operator delete (void *p, int) { ::operator delete (p); }
};

struct alignas (64) A
{
  int x;
  A (int x) : x (x) { note ("A(int)"); }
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

constexpr info s_ii = ctor (^^S, ^^int, 2);
constexpr info s_ll = ctor (^^S, ^^long, 2);
constexpr info s_d = ctor (^^S, ^^double, 1);
constexpr info s_il = ctor (^^S, ^^std::initializer_list<int>, 1);
constexpr info p_int = ctor (^^P, ^^int, 1);
constexpr info p_char = ctor (^^P, ^^char, 1);
constexpr info a_int = ctor (^^A, ^^int, 1);

int
main ()
{
  // new [:ctor:](args)
  S *p = new [:s_ii:](3, 4);
  check ("S(int,int)");
  if (p->a != 3 || p->b != 4)
    __builtin_abort ();
  delete p;
  check ("~S");

  // Overload resolution would pick S(int, int).
  p = new [:s_ll:](3, 4);
  check ("S(long,long)");
  if (p->a != 30 || p->b != 40)
    __builtin_abort ();
  delete p;
  check ("~S");

  // An explicit constructor is fine (direct-initialization).
  p = new [:s_d:](2.5);
  check ("S(double)");
  if (p->a != 2 || p->b != -1)
    __builtin_abort ();
  delete p;
  check ("~S");

  // new [:ctor:]{args}: S{1, 2} would pick the initializer-list
  // constructor; the elements are evaluated left to right.
  p = new [:s_ll:]{note_i (1), note_i (2)};
  check ("1;2;S(long,long)");
  if (p->a != 10 || p->b != 20)
    __builtin_abort ();
  delete p;
  check ("~S");

  // The initializer-list constructor takes the list.
  p = new [:s_il:]{1, 2, 3};
  check ("S(il)");
  if (p->a != 3)
    __builtin_abort ();
  delete p;
  check ("~S");

  // ::new
  p = ::new [:s_ll:](5, 6);
  check ("S(long,long)");
  if (p->a != 50)
    __builtin_abort ();
  ::delete p;
  check ("~S");

  // Placement new into a buffer, destroyed with a destructor splice.
  alignas (S) unsigned char buf[sizeof (S)];
  p = new (buf) [:s_ll:](7, 8);
  check ("S(long,long)");
  if ((void *) p != buf || p->a != 70 || p->b != 80)
    __builtin_abort ();
  p->[:dtor (^^S):]();
  check ("~S");
  p = ::new (static_cast<void *> (buf)) [:s_ii:]{note_i (1), note_i (2)};
  check ("1;2;S(int,int)");
  if ((void *) p != buf || p->a != 1 || p->b != 2)
    __builtin_abort ();
  p->[:dtor (^^S):]();
  check ("~S");

  // The class's operator new and operator delete are used.
  P *q = new [:p_char:](65);
  check ("P::new;P(char)");
  if (q->v != -65)
    __builtin_abort ();
  delete q;
  check ("P::delete");
  q = new (7) [:p_int:](65);
  check ("P::new(tag);7;P(int)");
  if (q->v != 65)
    __builtin_abort ();
  delete q;
  check ("P::delete");
  q = ::new [:p_int:]{9};
  check ("P(int)");
  ::delete q;
  check ("");

  // Over-aligned class: the aligned allocation function.
  A *r = new [:a_int:](1);
  check ("A(int)");
  if (reinterpret_cast<__UINTPTR_TYPE__> (r) % 64 != 0 || r->x != 1)
    __builtin_abort ();
  delete r;
}
