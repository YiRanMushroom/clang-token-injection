// Spec 3a.6 (MACRO-4, -fexperimental-macro-support -frelaxed-dependent-names):
// 'template' may be left out before a dependent member template, and a part
// that leaves it out is read at the instantiation even without a block or
// macro: a qualified name (T::g<6>()) alone or before a member one, and in
// the body of a member function of a class template, as in a function
// template's.
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support -frelaxed-dependent-names -fsyntax-only -verify %s
// expected-no-diagnostics
struct A {
  template <int N> static constexpr int g() { return N; }
  template <int N> constexpr int get() const { return N + 10; }
};
template <class T> constexpr int f1(T t) { return T::g<6>(); }
template <class T> constexpr int f2(T t) { return t.get<1>() + T::g<6>(); }
template <class T> constexpr int f3(T t) { return T::g<6>() + t.get<1>(); }
static_assert(f1(A{}) == 6 && f2(A{}) == 17 && f3(A{}) == 17);
template <class T> struct C {
  constexpr int h(T t) const { return t.get<1>(); }
  constexpr int k() const { return T::g<2>() + T::g<3>(); }
};
static_assert(C<A>{}.h(A{}) == 11 && C<A>{}.k() == 5);
template <class T> constexpr int lam(T t) { return [](auto u) { return u.get<2>(); }(t); }
static_assert(lam(A{}) == 12);
