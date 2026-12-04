// Converted from gcc/testsuite/g++.dg/decorators/exit-order.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// X2 decorators exit — @a @b decl runs a, then b: the decorators run in the order written; a decorator can be any expression that gives a callable (@append(1))

#include <meta>

// Adds `static constexpr int orderK = N;` to the open class, where K
// counts the members added before (visible at once).
struct appender {
  int n;
  consteval std::meta::decorator_result operator()(std::meta::info cls) const {
    auto k = static_data_members_of(cls, std::meta::access_context::unchecked()).size();
    return std::meta::add_members(^^{
      static constexpr int \(std::meta::id("order", k)) = \(std::meta::reflect_constant(n));
    });
  }
};
consteval appender append(int n) { return {n}; }

@append(1) @append(2) struct X { int v; };
static_assert(X::order0 == 1 and X::order1 == 2);

@append(10)
@append(20)
@append(30)
struct Y { };
static_assert(Y::order0 == 10 and Y::order1 == 20 and Y::order2 == 30);

int main() {
  X x{4};
  if (x.v + X::order0 + Y::order2 != 35) __builtin_abort();
}
