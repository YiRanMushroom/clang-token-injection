// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// Spec 7.1/7.3: the parameter type of what is called decides whether a
// decorator gets the declaration's tokens, also when the decorator is a
// pointer to a function or an expression in parentheses (review D4).

#include <meta>
using namespace std::meta;

consteval decorator_result mk(token_sequence d) { return replace(^^{ static inline \(d) }); }
struct S { @(mk) int a = 1; };
constexpr auto p = &mk;
struct T { @p int b = 2; };
consteval decorator_result (*pick(bool))(token_sequence) { return &mk; }
struct U { @(pick(true)) int c = 3; };
constexpr auto &r = mk;
struct V { @r int d = 4; };
int sum = S::a + T::b + U::c + V::d;

// An info decorator through a pointer is one too.
consteval decorator_result same(info) { return keep(); }
constexpr auto q = &same;
@q int e = 5;
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
