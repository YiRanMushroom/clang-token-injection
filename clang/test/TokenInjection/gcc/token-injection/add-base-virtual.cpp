// Converted from gcc/testsuite/g++.dg/token-injection/add-base-virtual.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// add_base: virtual bases.  A class without virtual bases gets one; a class with a virtual base gets another base that shares it (diamond); the most derived class initializes the shared base once; layout, conversions and construction order at run time; several additions keep the order of addition after the written bases

#include <meta>
#include <string>
using namespace std::meta;

constexpr auto ctx = access_context::unchecked();
std::string order;

struct V { int v; V() : v(1) { order += "V"; } V(int x) : v(x) { order += "V"; } };
struct L : virtual V { int l = 2; L() { order += "L"; } };
struct R : virtual V { int r = 3; R() { order += "R"; } };
struct W { int w = 4; W() { order += "W"; } };
struct X { int x = 5; X() { order += "X"; } };

// No virtual base before the addition.
struct P {
  int p = 6;
  consteval { add_base(^^P, define_base(^^V, {.is_virtual = true})); }
  P() { order += "P"; }
};
static_assert(is_virtual(bases_of(^^P, ctx)[0]));
static_assert(!std::is_aggregate_v<P>);

// A written base with a virtual base, then two additions; R shares V.
struct D : L {
  consteval {
    add_base(^^D, ^^W);
    add_base(^^D, ^^R);
    add_base(^^D, ^^X);
  }
  D() : V(9) { order += "D"; }
};
static_assert(bases_of(^^D, ctx).size() == 4);
static_assert(type_of(bases_of(^^D, ctx)[0]) == ^^L);
static_assert(type_of(bases_of(^^D, ctx)[1]) == ^^W);
static_assert(type_of(bases_of(^^D, ctx)[2]) == ^^R);
static_assert(type_of(bases_of(^^D, ctx)[3]) == ^^X);

// A class derived from D sees all of it.
struct E : D { E() { order += "E"; } };

int main() {
  order.clear();
  P p;
  if (order != "VP" || p.v != 1 || p.p != 6)
    __builtin_abort();
  V &pv = p;
  if (&pv.v != &p.v)
    __builtin_abort();

  order.clear();
  D d;
  // Virtual base first, then the direct bases in order of addition.
  if (order != "VLWRXD")
    __builtin_abort();
  if (d.v != 9 || d.l != 2 || d.w != 4 || d.r != 3 || d.x != 5)
    __builtin_abort();
  L &l = d;
  R &r = d;
  V &v1 = l, &v2 = r;
  if (&v1 != &v2 || &v1 != static_cast<V *>(&d))
    __builtin_abort();
  // Non-virtual direct bases are laid out in order of declaration.
  char *b = reinterpret_cast<char *>(&d);
  char *pl = reinterpret_cast<char *>(static_cast<L *>(&d));
  char *pw = reinterpret_cast<char *>(static_cast<W *>(&d));
  char *pr = reinterpret_cast<char *>(static_cast<R *>(&d));
  char *px = reinterpret_cast<char *>(static_cast<X *>(&d));
  if (!(b == pl && pl < pw && pw < pr && pr < px))
    __builtin_abort();

  order.clear();
  E e;
  if (order != "VLWRXDE" || e.v != 1)
    __builtin_abort();
}
