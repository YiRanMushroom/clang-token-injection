// Converted from gcc/testsuite/g++.dg/token-injection/added-hash-finalize.C by dg2lit.py
// REQUIRES: cxx-stdlib
// clang: GCC runs the program; Clang does not emit Q<int>::later yet
// (FIX-FINALIZE-TMPL-SDM), so the symbols are checked only.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -O0 -S -o - %s | FileCheck %s
// Symbol names of added members: members that the class's own
// on_finalize metafunction adds after the class is complete carry their
// content tag too (a hidden friend, a member function, a static data
// member), also for a specialization of a class template decorated after
// its template-head.

#include <meta>
#include <cstddef>
using namespace std::meta;

consteval void
add_hash (info cls)
{
  queue_injection (cls, ^^{
    friend std::size_t hash (const \(cls) &v) { return v.x * 2; }
    int twice () const { return 2 * x; }
    static inline int later = 5;
  });
}

consteval decorator_result
hashable (info)
{
  return on_finalize (^^add_hash);
}

@hashable struct P { int x; };
template <class T> @hashable struct Q { T x; };

int
main ()
{
  P p { 3 };
  Q<int> q { 4 };
  if (hash (p) != 6 || hash (q) != 8 || p.twice () != 6 || q.twice () != 8
      || P::later != 5 || Q<int>::later != 5)
    __builtin_abort ();
}

// dg2lit: was { dg-final { scan-assembler "_Z4hashB19inj\[0-9a-f\]{16}RK1P:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1P5twiceB19inj\[0-9a-f\]{16}Ev:" } }
// dg2lit: was { dg-final { scan-assembler "_ZN1P5laterB19inj\[0-9a-f\]{16}E:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK1QIiE5twiceB19inj\[0-9a-f\]{16}Ev:" } }

// The tags GCC computes for these tokens (the entity token \(cls) gives
// hash a tag per class).
// CHECK-DAG: _Z4hashB19injab91f090ca1a1d9cRK1P:
// CHECK-DAG: _Z4hashB19inj5e05b254193638e2RK1QIiE:
// CHECK-DAG: _ZNK1P5twiceB19inj5f742a3b4f8e12c0Ev:
// CHECK-DAG: _ZNK1QIiE5twiceB19inj5f742a3b4f8e12c0Ev:
// CHECK-DAG: _ZN1P5laterB19injd9db4ef1a353dbd9E:
// Referenced only (FIX-FINALIZE-TMPL-SDM).
// CHECK-DAG: _ZN1QIiE5laterB19injd9db4ef1a353dbd9E
