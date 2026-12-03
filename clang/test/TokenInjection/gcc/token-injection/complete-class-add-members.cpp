// Converted from gcc/testsuite/g++.dg/token-injection/complete-class-add-members.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Additions to a complete class: queue_injection (^^C, seq) from the
// on_finalize of the class's own decorator may add member functions (also
// templates and static ones), static data members, nested types, aliases,
// enumerators and friends; the layout does not change and later uses see
// the new members.

#include <meta>

// The class's own decorator adds from its on_finalize (only it may still
// add to the complete class).
template <std::meta::info F>
consteval std::meta::decorator_result fin (std::meta::info)
{ return std::meta::on_finalize (F); }

consteval void add_all (std::meta::info a)
{
  std::meta::queue_injection (a, ^^{
    int twice () const { return 2 * v; }
    int later () const;
    static int count;
    static constexpr int k = 9;
    static inline int counter = 2;
    struct Inner { int z = 4; };
    using value_type = long;
    enum E { e1 = 21, e2 };
    template <class T> T as () const { return T (v) + 1; }
    static int sf () { return 11; }
    int operator() (int x) const { return v * x; }
    A &operator= (int x) { v = x; return *this; }
    friend int peek (const A &a) { return a.v + 100; }
  });
}

@fin<^^add_all> struct A { int v; };

A a0 { 3 };

int A::count = 5;
int A::later () const { return v + 1000; }

static_assert (sizeof (A) == sizeof (int));
static_assert (std::is_trivially_copyable_v<A>);
static_assert (std::is_aggregate_v<A>);

int
main ()
{
  if (a0.twice () != 6 || a0.later () != 1003)
    __builtin_abort ();
  if (A::k != 9 || A::count != 5 || A::counter != 2)
    __builtin_abort ();
  if (A::Inner {}.z != 4 || A::e2 != 22)
    __builtin_abort ();
  A::value_type x = 1;
  if (sizeof (x) != sizeof (long))
    __builtin_abort ();
  if (a0.as<long> () != 4 || A::sf () != 11 || a0 (5) != 15)
    __builtin_abort ();
  A b { 1 };
  b = 8;
  if (b.v != 8 || peek (b) != 108)
    __builtin_abort ();
}
