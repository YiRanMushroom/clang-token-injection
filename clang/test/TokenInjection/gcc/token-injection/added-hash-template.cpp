// Converted from gcc/testsuite/g++.dg/token-injection/added-hash-template.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -O0 -S -o - %s | FileCheck %s --implicit-check-not=_ZNK3BoxIiE3big
// Symbol names of added members of a class template: a consteval block of
// the template injects into each specialization as it is instantiated, and
// the members are hashed from the tokens injected there (the same tokens
// for every T here, so the same tag; an explicit instantiation emits them
// with it); the instantiations of an added member function template and
// the members of an added nested class carry the tag too; a member that
// only some specializations get.

#include <meta>

template <class T>
struct Box {
  T v;
  consteval {
    std::meta::queue_injection (^^{
      T get () const { return v; }
      template <class U> U as () const { return U (v); }
      struct Item { T t; int item () const { return int (t); } };
    });
  }
  consteval {
    if (sizeof (T) > 4)
      std::meta::queue_injection (^^{ int big () const { return 8; } });
  }
};

template struct Box<int>;
template struct Box<long>;
template long Box<int>::as<long> () const;

int use_item (Box<long>::Item i) { return i.item (); }

// Members injected while a specialization is instantiated are not
// template instantiations: the explicit instantiation does not emit them
// (KNOWN_ISSUES 464), a use does.
int use_get (Box<int> &a, Box<long> &b) { return a.get () + b.get () + b.big (); }

// dg2lit: was { dg-final { scan-assembler "_ZNK3BoxIiE3getB19inj(\[0-9a-f\]{16})Ev:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK3BoxIlE3getB19inj\[0-9a-f\]{16}Ev:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK3BoxIiE2asB19inj\[0-9a-f\]{16}IlEET_v:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK3BoxIlE3bigB19inj\[0-9a-f\]{16}Ev:" } }
// dg2lit: was { dg-final { scan-assembler-not "_ZNK3BoxIiE3big" } }
// dg2lit: was { dg-final { scan-assembler "_Z8use_itemN3BoxIlE4ItemB19inj\[0-9a-f\]{16}E:" } }
// dg2lit: was { dg-final { scan-assembler "_ZNK3BoxIlE4ItemB19inj\[0-9a-f\]{16}4itemEv:" } }

// The tags GCC computes for these tokens.
// CHECK-DAG: _ZNK3BoxIiE3getB19injcbe6185095ecee4cEv:
// CHECK-DAG: _ZNK3BoxIlE3getB19injcbe6185095ecee4cEv:
// CHECK-DAG: _ZNK3BoxIiE2asB19inj37805ebe91796c3cIlEET_v:
// CHECK-DAG: _ZNK3BoxIlE3bigB19injb5057efb70453b1eEv:
// CHECK-DAG: _Z8use_itemN3BoxIlE4ItemB19inj418a88285fd2319dE:
// CHECK-DAG: _ZNK3BoxIlE4ItemB19inj418a88285fd2319d4itemEv:
