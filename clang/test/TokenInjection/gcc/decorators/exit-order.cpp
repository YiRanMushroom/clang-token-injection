// Converted from gcc/testsuite/g++.dg/decorators/exit-order.C by dg2lit.py
// REQUIRES: token-injection-run
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection -fmetaclass -ftoken-reflections %s -o %t
// RUN: %t
// X2 decorators exit — @a @b decl is a(b(decl)): the decorator nearest to the declaration runs first; a decorator can be any expression that gives a callable (@append(1))

#include <meta>

// Adds `static constexpr int orderK = N;` to the open class, where K
// counts the members added before (visible at once).
struct appender {
  int n;
  consteval std::meta::decorator_result operator()(std::meta::info cls) const {
    auto k = static_data_members_of(cls, std::meta::access_context::unchecked()).size();
    return std::meta::add_members(^^{
      static constexpr int \(std::meta::id("order", k)) = \(n);
    });
  }
};
consteval appender append(int n) { return {n}; }

@append(1) @append(2) struct X { int v; };
static_assert(X::order0 == 2 and X::order1 == 1);

@append(10)
@append(20)
@append(30)
struct Y { };
static_assert(Y::order0 == 30 and Y::order1 == 20 and Y::order2 == 10);

int main() {
  X x{4};
  if (x.v + X::order0 + Y::order2 != 16) __builtin_abort();
}
