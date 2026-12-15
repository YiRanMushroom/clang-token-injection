// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// Spec 3.7: a macro call in a generic lambda that depends on the lambda's own
// parameter waits for the instantiation of the call operator, also when the
// lambda is in a template: the instantiation of the enclosing template keeps
// it waiting (its level counts though no name in scope stands for it).
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq int_impl(seq, seq) { return ^^{ 1 }; }
consteval seq long_impl(seq, seq) { return ^^{ 2 }; }
consteval pick!(int) = int_impl;
consteval pick!(long) = long_impl;

template <class T> constexpr int in_template(T t) {
  auto l = [](auto x) { return pick!(x); };
  return l(t) * 10 + l(1L);
}
static_assert(in_template(1) == 12 && in_template(1L) == 22);

template <class T> struct S {
  static constexpr int f() {
    auto l = [](auto x) { return pick!(x); };
    return l(T{});
  }
};
static_assert(S<int>::f() == 1 && S<long>::f() == 2);
