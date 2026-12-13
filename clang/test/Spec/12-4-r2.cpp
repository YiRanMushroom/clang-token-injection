// recon/spec/behavior.md 12.4, 0.2 (FIX-12-4-GENERIC-LAMBDA): a local declaration of a generic
// lambda in a template is decorated for each specialization it belongs to: its decorators run when
// the lambda's call operator is instantiated, with the enclosing template's arguments already
// substituted, not lost at the instantiation of the enclosing template, and not run there.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

consteval decorator_result rl(info v) { return replace(^^{ long \(id(identifier_of(v))) = 7; }); }
template <int N> consteval decorator_result rn(info v) {
  return replace(^^{ long \(id(identifier_of(v))) = \(reflect_constant(N)); });
}
consteval decorator_result ra(info v) { return replace(^^{ using \(id(identifier_of(v))) = long; }); }
consteval decorator_result am(info) { return add_members(^^{ static constexpr int k() { return 9; } }); }
consteval decorator_result ae(info e) { return replace(^^{ enum \(id(identifier_of(e))) : long { z = 3 }; }); }

// Each kind of local declaration.
template <class T> constexpr int var() { return [](auto) { @rl int c = 1; return (int)sizeof(c) + c; }(0); }
template <class T> constexpr int alias() { return [](auto x) { @ra using A = decltype(x); return (int)sizeof(A); }(0); }
template <class T> constexpr int cls() { return [](auto) { @am struct L { }; return L::k(); }(0); }
template <class T> constexpr int enm() { return [](auto) { @ae enum E { z = 1 }; return (int)sizeof(E) + z; }(0); }
static_assert(var<int>() == 15 && alias<int>() == 8 && cls<int>() == 9 && enm<int>() == 11);

// Arguments that use the parameters of the template and of the lambda.
template <class T> constexpr int outer() { return [](auto) { @rn<sizeof(T)> int c = 1; return c; }(0); }
template <class T> constexpr int inner() { return [](auto x) { @rn<sizeof(x)> int c = 1; return c; }(0); }
static_assert(outer<short>() == 2 && inner<int>() == 4);

// Nested generic lambdas; a generic lambda in a member function of a class template.
template <class T> constexpr int nested() {
  return [](auto) { return [](auto) { @rl int c = 1; return c; }(0); }(0);
}
template <class T> struct C { constexpr int m() { return [](auto) { @rl int c = 1; return c; }(0); } };
static_assert(nested<int>() == 7 && C<int>().m() == 7);

// Once for each specialization of the call operator, not at the instantiation of the template.
consteval decorator_result boom(info) { throw 1; }
template <class T> constexpr int unused() { auto l = [](auto) { @boom int c = 1; return c; }; return 0; }
static_assert(unused<int>() == 0);
template <class T> constexpr int used() { return [](auto) { @boom int c = 1; return c; }(0); } // expected-error {{the call of the decorator is not a constant expression}}
int u = used<int>();
