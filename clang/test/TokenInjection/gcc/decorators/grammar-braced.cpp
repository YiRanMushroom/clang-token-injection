// Converted from gcc/testsuite/g++.dg/decorators/grammar-braced.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Decorator grammar: after the name, one braced-init-list instead of the
// call makes the decorator object (designated initializers allowed); a
// class template is deduced or given template arguments.  Each decorator
// defines the declared function with define_outside.

#include <meta>

using dr = std::meta::decorator_result;

namespace mixin {
  enum class at { front, back };
  struct inject {
    int predicate = 0;
    at where = at::back;
    consteval dr operator()(std::meta::info p) const {
      int v = predicate * 10 + (where == at::front ? 1 : 2);
      return std::meta::define_outside(^^{ int \(std::meta::id(identifier_of(p)))() { return \(std::meta::reflect_constant(v)); } });
    }
  };
}

template <class T>
struct tag {
  T a, b;
  consteval dr operator()(std::meta::info p) const {
    return std::meta::define_outside(^^{ int \(std::meta::id(identifier_of(p)))() { return \(std::meta::reflect_constant(a + b)); } });
  }
};

@mixin::inject{ .predicate = 3, .where = mixin::at::front } int f();
@mixin::inject{} int g();
@tag<int>{1, 2} int h();
@tag{4, 5} int k();
@(mixin::inject{ .predicate = 7 }) int m();

int main() {
  if (f() != 31 || g() != 2 || h() != 3 || k() != 9 || m() != 72)
    __builtin_abort ();
}
