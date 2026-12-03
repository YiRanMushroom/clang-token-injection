// Converted from gcc/testsuite/g++.dg/decorators/inst-replace-recursion.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Replace at instantiation: recursion.  The replacement of Box<N>
// instantiates Box<N - 1>, which is replaced too; the injected-class-name
// and Box<N> in the tokens name the specialization being defined.

#include <meta>

using namespace std::meta;

consteval decorator_result chain(info spec) {
  if (extract<int>(template_arguments_of(spec)[0]) == 0)
    return keep();
  return replace(^^{
    struct Box {
      Box<N - 1> prev;
      static constexpr int depth = N;
      Box* self = this;
      Box<N>* other = nullptr;
      int sum() const { return N + prev.sum(); }
    };
  });
}
consteval decorator_result hooked(info) { return on_instantiation(^^chain); }

@hooked template <int N> struct Box {
  static constexpr int depth = 0;
  int sum() const { return 0; }
};

static_assert(Box<5>::depth == 5 && Box<0>::depth == 0);
static_assert(__is_same(decltype(Box<3>::self), Box<3>*));
static_assert(__is_same(decltype(Box<3>::other), Box<3>*));
static_assert(__is_same(decltype(Box<3>::prev), Box<2>));

int main() {
  Box<4> b;
  if (b.sum() != 10 || b.self != &b || b.prev.prev.self != &b.prev.prev)
    __builtin_abort ();
}
