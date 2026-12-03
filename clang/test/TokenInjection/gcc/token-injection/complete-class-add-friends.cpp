// Converted from gcc/testsuite/g++.dg/token-injection/complete-class-add-friends.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Additions to a complete class: friend declarations may be added to a
// complete class from the on_finalize of its own decorator, to a plain
// class and to a class template specialization; a hidden friend defined
// there is found by argument-dependent lookup from then on.  Friend classes
// too.

#include <meta>
#include <cstddef>

using std::meta::queue_injection;

// The class's own decorator adds from its on_finalize (only it may still
// add to the complete class).
template <std::meta::info F>
consteval std::meta::decorator_result fin (std::meta::info)
{ return std::meta::on_finalize (F); }

struct C;
consteval void c_friends (std::meta::info c)
{
  queue_injection (c, ^^{
    friend std::size_t hash (const C &c) { return c.v * 3; }
    friend struct Peeker;
  });
}
@fin<^^c_friends> struct C { int v = 4; };
C c0;

// Per specialization (a decorator after the template-head).
consteval void x_friends (std::meta::info x)
{
  queue_injection (x, ^^{
    friend std::size_t hash (const \(x) &x) { return x.t + 100; }
  });
}
template <class T> @fin<^^x_friends> struct X { T t; };
X<int> x0 { 5 };

consteval void p_friend (std::meta::info p)
{ queue_injection (p, ^^{ friend struct Peeker; }); }
@fin<^^p_friend> class P { int secret = 9; };
P p0;
struct Peeker { static int peek (const P &p) { return p.secret; } };

int
main ()
{
  if (hash (c0) != 12 || hash (x0) != 105 || Peeker::peek (p0) != 9)
    __builtin_abort ();
}
