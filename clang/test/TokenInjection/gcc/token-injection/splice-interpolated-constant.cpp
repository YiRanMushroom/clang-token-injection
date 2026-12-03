// Converted from gcc/testsuite/g++.dg/token-injection/splice-interpolated-constant.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fsplice-ctor-dtor %s -o %t
// RUN: %t
// In injected tokens, [: \(std::meta::reflect_constant(c)) :] splices the
// reflection c, like [: \(c) :] (combination test round 2).
#include <meta>
struct W { int v; W() : v(1) {} explicit W(int x) : v(x) {} };
consteval std::meta::info ctor1() {
  for (auto m : members_of(^^W, std::meta::access_context::unchecked()))
    if (is_constructor(m) && parameters_of(m).size() == 1
	&& !is_copy_constructor(m) && !is_move_constructor(m))
      return m;
  return {};
}
constexpr auto C1 = ctor1();
consteval { std::meta::queue_injection(^^{ W* d1(int x) { return new [: \(C1) :](x); } }); }
consteval { std::meta::queue_injection(^^{ W* d2(int x) { return new [: \(std::meta::reflect_constant(C1)) :](x); } }); }
consteval { std::meta::queue_injection(^^{ W d3(int x) { return [: \(C1) :](x); } }); }
consteval { std::meta::queue_injection(^^{ W d4(int x) { return [: \(std::meta::reflect_constant(C1)) :](x); } }); }
constexpr int k = 7;
consteval { std::meta::queue_injection(^^{ int d5() { return [: \(std::meta::reflect_constant(^^k)) :]; } }); }
int main() {
  W *a = d1(2), *b = d2(3);
  if (a->v != 2 || b->v != 3 || d3(4).v != 4 || d4(5).v != 5 || d5() != 7)
    __builtin_abort ();
  delete a;
  delete b;
}
