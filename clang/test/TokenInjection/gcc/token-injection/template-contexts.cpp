// Converted from gcc/testsuite/g++.dg/token-injection/template-contexts.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// M6 — injection at instantiation: access, nested classes, partial specializations, parameter kinds, member and lambda templates, late parsed parts

#include <meta>
#include <utility>
// access: the block's position decides
template <class T> class Acc {
  T x = 1;
public:
  consteval { queue_injection(^^{ T pub() const { return x + priv(); } }); }
private:
  consteval { queue_injection(^^{ T priv() const { return 1; } }); }
};
int a1 = Acc<int>().pub();
// nested class of a class template, member class template, both parameter levels by name
template <class T> struct Out {
  struct In { consteval { queue_injection(^^{ static constexpr int s = sizeof(T); }); } };
  template <class U> struct Tm { consteval { queue_injection(^^{ static constexpr int s = sizeof(T) * 100 + sizeof(U); T t; U u; }); } };
};
static_assert(Out<char>::In::s == 1 && Out<short>::Tm<char>::s == 201);
// partial specialization: its own parameters
template <class T, int N> struct P { consteval { queue_injection(^^{ static constexpr int v = N; }); } };
template <class Q, int M> struct P<Q*, M> { consteval { queue_injection(^^{ static constexpr int v = -M; using pointee = Q; }); } };
static_assert(P<int, 3>::v == 3 && P<int*, 3>::v == -3);
P<long*, 1>::pointee pl = 1L;
// non-type and template template parameters
template <auto V, template <class> class TT> struct NT { consteval { queue_injection(^^{ static constexpr auto v = V; using type = TT<int>; }); } };
template <class> struct Id {};
static_assert(NT<5, Id>::v == 5);
NT<5, Id>::type idv;
// member function template of a class template with a block
template <class T> struct MF {
  template <class U> static int f(U u) { consteval { queue_injection(^^{ T t = 1; U w = u; return t + w; }); } }
};
int mf = MF<int>::f(2L);
// generic lambda in a function template
template <class T> int gl(T t) {
  auto l = [](auto u) { consteval { queue_injection(^^{ return u + 1; }); } };
  return l(t);
}
int glv = gl(1);
// dependent base, injected constructor, NSDMI, default argument, noexcept
template <class B> struct D : B {
  consteval { queue_injection(^^{
    int extra = this->base_v + 1;
    D() : B() {}
    int h(int k = sizeof(B)) noexcept(noexcept(B())) { return k + extra + this->base_v; }
  }); }
};
struct Base { int base_v = 5; };
int dv = D<Base>().h();
int main() {}
