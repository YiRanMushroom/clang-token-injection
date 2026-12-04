// Converted from gcc/testsuite/g++.dg/decorators/fn-template-template-code.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Decorators after the template-head of a function template run on each
// specialization that is used (substituted with its arguments); the
// template itself is unchanged: if constexpr discards, requires
// expressions, packs, dependent names, non-type and template template
// parameters behave as in any template.  (The version whose decorator
// replaced the function, its result parsed as template code, is
// fn-template-template-code-needs-set_body.C.)

#include <meta>

using dr = std::meta::decorator_result;
// Each use sees a specialization, not the template.
consteval dr same(std::meta::info p) {
  if (not has_template_arguments(p) or not is_function(p)) throw "not a specialization";
  return std::meta::keep();
}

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

// The decorator expression may depend on the template parameters: a
// helper defined next to the template for each specialization used.
template <class T>
consteval dr with_helper(std::meta::info f) {
  return std::meta::define_outside(^^{
    constexpr int \(std::meta::id("helper_", sizeof(T)))() { return \(std::meta::reflect_constant(sizeof(T))) * 10; }
  });
}
template <class T> @with_helper<T> constexpr int hp(T t) { return t.v; }
static_assert(hp(A{}) == 4);
static_assert(hp(B{}) == 1);
static_assert(helper_4() == 40 and helper_8() == 80);

int main() {
  if (f(B{}) != 7 || g(1, 2) != 3 || hp(A{}) != 4)
    __builtin_abort ();
}
