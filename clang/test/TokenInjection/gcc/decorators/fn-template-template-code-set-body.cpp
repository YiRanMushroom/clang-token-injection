// Converted from gcc/testsuite/g++.dg/decorators/fn-template-template-code-set-body.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Decorators of function template specializations (ported to set_body,
// open-entity): the template is parsed as written and its specializations
// behave as in a template (if constexpr discards, requires expressions,
// packs, dependent names, non-type and template template parameters); a
// decorator that replaces the body of a specialization: the new body is
// parsed as that specialization's body, with the template parameter names
// bound to its arguments.

#include <meta>

using namespace std::meta;
consteval decorator_result same(info) { return keep(); }

struct A { int v = 4; using type = long; };
struct B { int v = 1; int w = 7; };

template <class T> @same constexpr int f(T t) {
  if constexpr (requires { t.w; }) return t.w;
  else return t.v;
}
static_assert(f(A{}) == 4);
static_assert(f(B{}) == 7);

template <class... Ts> @same constexpr int g(Ts... ts) { return (0 + ... + ts); }
static_assert(g(1, 2, 3) == 6);
static_assert(g() == 0);

template <class T> @same constexpr int h(T) {
  if constexpr (sizeof(T) > 100) static_assert(false);
  return sizeof(typename T::type);
}
static_assert(h(A{}) == sizeof(long));

template <int N, class T> @same constexpr int nt(T t) { return N * t; }
static_assert(nt<3>(2) == 6);

template <class T> struct Box { T x; };
template <template <class> class TT, class T> @same constexpr T tt(TT<T> b) { return b.x; }
static_assert(tt(Box<int>{5}) == 5);

// A new body per specialization, with a local helper; T is bound.
consteval decorator_result with_helper(info f) {
  auto p = parameters_of(f);
  set_body(f, ^^{ {
    auto helper = [](\(type_of(p[0])) x) { return x.v * 10; };
    return helper(t) + sizeof(T);
  } });
  return keep();
}
template <class T> @with_helper constexpr int hp(T t) { return 0; }
static_assert(hp(A{}) == 40 + sizeof(A));
static_assert(hp(B{}) == 10 + sizeof(B));

int main() {
  if (f(B{}) != 7 || g(1, 2) != 3 || hp(A{}) != 40 + (int) sizeof(A))
    __builtin_abort ();
}
