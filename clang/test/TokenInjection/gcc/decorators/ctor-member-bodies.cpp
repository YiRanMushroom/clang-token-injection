// Converted from gcc/testsuite/g++.dg/decorators/ctor-member-bodies.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Decorated constructors and member functions run on the real member of
// the open class, before its body and mem-initializers are parsed (they
// wait for the class, as always); the member is a constructor of its class.
// Combination test round 2 (open-entity design; the case that replaced a
// constructor is in ctor-member-bodies-needs-set_body.C).

#include <meta>
using namespace std::meta;
consteval decorator_result same(info) { return keep(); }
consteval decorator_result is_ctor(info p) {
  if (!is_constructor(p) || parameters_of(p).size() != 1
      || type_of(parameters_of(p)[0]) != ^^int)
    throw "not the constructor";
  return keep();
}
struct WithCtor {
  int v;
  @same WithCtor(int x) : v(x) {}
  @same explicit WithCtor(long x, int) : v(x * 2) {}
};
struct C2 {
  int v;
  @is_ctor constexpr C2(int x) : v(x + 1) {}
};
struct M {
  int v = 4;
  @same int get() const { return v + w(); }
  int w() const { return 1; }
};
int main(){
  WithCtor w(3); WithCtor w2(5L, 0);
  C2 c(1);
  M m;
  if (w.v != 3 || w2.v != 10 || c.v != 2 || m.get() != 5)
    __builtin_abort ();
}
