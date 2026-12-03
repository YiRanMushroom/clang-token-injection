// Converted from gcc/testsuite/g++.dg/token-injection/add-base-init.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// add_base with an initializer: the tokens (( ... ) or { ... }) initialize the base in every user-provided constructor of the class whose mem-initializer list does not name it (in-class and out-of-class definitions, constructors without a ctor-initializer); constructors inherited from that base initialize it themselves; a constructor that names the base keeps its own initializer; a delegating constructor gets nothing; the names in the initializer are looked up in the constructor (members, parameters if present); construction order follows the bases, not the order of the mem-initializers

#include <meta>
#include <string>
using namespace std::meta;

std::string order;

struct Counter {
  int start;
  Counter(int s) : start(s) { order += "C" + std::to_string(s); }
};
struct Pair {
  int a, b;
  Pair(int x, int y) : a(x), b(y) { order += "P"; }
};
struct First {
  int f;
  First(int x) : f(x) { order += "F"; }
};

struct S : First {
  static constexpr int seed = 21;
  consteval {
    add_base(^^S, ^^Counter, ^^{ (seed * 2) });
    add_base(^^S, ^^Pair, ^^{ { 1, 2 } });
  }
  int m;
  S() : First(0), m(5) { order += "S"; }		// both appended
  S(int x) : Counter(x), First(x) { order += "s"; }	// names Counter
  S(int x, int y);					// defined below
  S(const char *) : S() { order += "d"; }		// delegating
  S(char c) : First(c) { order += "c"; }
};
S::S(int, int y) : First(y), Pair(y, y) { order += "o"; }

// Inheriting constructors initialize the base they come from themselves;
// the user-provided constructor uses the initializer.
struct Base2 {
  int q;
  Base2(int x) : q(x) { order += "B" + std::to_string(x); }
};
struct I {
  consteval { add_base(^^I, ^^Base2, ^^{ (7) }); }
  using Base2::Base2;		// visible: Base2 is a base now
  I() { order += "i"; }
};

// No ctor-initializer at all.
struct N {
  consteval { add_base(^^N, ^^Counter, ^^{ (3) }); }
  int x;
  N() { x = start; }
};

int main() {
  order.clear();
  S s1;
  if (order != "FC42PS" || s1.start != 42 || s1.a != 1 || s1.b != 2)
    __builtin_abort();

  order.clear();
  S s2(9);
  if (order != "FC9Ps" || s2.start != 9 || s2.f != 9)
    __builtin_abort();

  order.clear();
  S s3(1, 4);
  if (order != "FC42Po" || s3.a != 4 || s3.f != 4)
    __builtin_abort();

  order.clear();
  S s4("x");
  if (order != "FC42PSd" || s4.m != 5)
    __builtin_abort();

  order.clear();
  S s5('A');
  if (order != "FC42Pc" || s5.f != 'A')
    __builtin_abort();

  order.clear();
  I i(8);
  if (order != "B8" || i.q != 8)
    __builtin_abort();
  order.clear();
  I j;
  if (order != "B7i" || j.q != 7)
    __builtin_abort();

  order.clear();
  N n;
  if (order != "C3" || n.x != 3)
    __builtin_abort();
}
