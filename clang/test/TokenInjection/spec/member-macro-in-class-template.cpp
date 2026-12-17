// Spec 3.2 (MACRO-6; -fexperimental-macro-support): @std::meta::macro on a
// static member function of a class template declares the macro in each
// specialization; from inside the template, read at the instantiation, it
// is found unqualified, through the injected class name, through M<T>, in
// an out-of-class member definition and in a block.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
template <class T> struct M {
  @std::meta::macro static consteval seq m(seq, seq a) {
    return ^^{ (\(a)) + (int)sizeof(\(^^T)) };
  }
  constexpr int u1(int x) const { return m!(x); }
  constexpr int u2(int x) const { return M::m!(x); }
  constexpr int u3(int x) const { return M<T>::m!(x); }
  constexpr int u4(int x) const;
  constexpr int u5(int x) const {
    return (consteval { std::meta::queue_injection(^^{ M::m!(x) }); });
  }
  struct Inner {
    constexpr int u6(int x) const { return m!(x); }
  };
};
template <class T> constexpr int M<T>::u4(int x) const { return M::m!(x); }
static_assert(M<char>{}.u1(1) == 2 && M<char>{}.u2(1) == 2 &&
              M<char>{}.u3(1) == 2 && M<char>{}.u4(1) == 2 &&
              M<char>{}.u5(1) == 2 && M<int>{}.u1(1) == 5);
static_assert(M<short>::Inner{}.u6(1) == 3);
static_assert(M<int>::m!(1) == 5);
