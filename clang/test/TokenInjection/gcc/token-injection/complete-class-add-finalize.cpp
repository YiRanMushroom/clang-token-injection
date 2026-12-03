// Converted from gcc/testsuite/g++.dg/token-injection/complete-class-add-finalize.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Additions to a complete class: an on_finalize metafunction runs on the
// complete class and may add members that do not change it with
// queue_injection (cls, ...) or add_members: a hidden friend (the derive
// pattern of ti::hashable), member functions, static data members; for a
// plain class and for each specialization of a class template decorated
// after its template-head.

#include <meta>
#include <cstddef>
using namespace std::meta;

consteval void
add_hash (info cls)
{
  queue_injection (cls, ^^{
    friend std::size_t hash (const \(cls) &v) { return v.x * 2; }
    int twice () const { return 2 * x; }
  });
}

consteval decorator_result
add_more (info)
{
  return add_members (^^{ static constexpr int tag = 7; });
}

consteval decorator_result
hashable (info)
{
  return on_finalize (^^add_hash).with_next (on_finalize (^^add_more));
}

@hashable struct P { int x; };
template <class T> @hashable struct Q { T x; };

int
main ()
{
  P p { 3 };
  Q<int> q { 4 };
  if (hash (p) != 6 || hash (q) != 8 || p.twice () != 6 || q.twice () != 8)
    __builtin_abort ();
  if (P::tag != 7 || Q<int>::tag != 7)
    __builtin_abort ();
}
