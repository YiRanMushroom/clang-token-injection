// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// Spec 0.1, 3.3: a receiver call in a typed argument runs once, with the
// receiver the parser read (the postfix-expression before its `.`), and the
// outer macro receives that result. A second run would define counter::ran
// again; a wrong receiver would not compile.

#include <meta>
using seq = std::meta::token_sequence;
namespace counter {}
consteval seq once_len(seq r, seq) {
  queue_injection(^^counter, ^^{ int ran = 1; });
  return ^^{ (\(r)) };
}
consteval len!(this auto&&, ...) = once_len;
consteval seq s1(seq, seq a) { return ^^{ \(a) }; }
consteval show!(int) = s1;
template <class T> constexpr int f(int x) { return x; }
static_assert(show!(f<int>(3).len!()) == 3);

namespace counter2 {}
consteval seq once_len2(seq r, seq) {
  queue_injection(^^counter2, ^^{ int ran = 1; });
  return ^^{ (\(r)) };
}
consteval len2!(this auto&&, ...) = once_len2;
static_assert(show!(static_cast<int>(4).len2!()) == 4);

consteval seq size_impl(seq r, seq) { return ^^{ (\(r)).size() }; }
consteval size!(this auto&&, ...) = size_impl;
struct P { int v; constexpr int size() const { return v; } };
static_assert(show!(P{5}.size!()) == 5);

// An operand of an operator macro.
namespace counter3 {}
consteval seq once_len3(seq r, seq) {
  queue_injection(^^counter3, ^^{ int ran = 1; });
  return ^^{ (\(r)) };
}
consteval len3!(this auto&&, ...) = once_len3;
struct W { int v; };
consteval seq plus_impl(seq w, seq n) { return ^^{ (\(w)).v + (\(n)) }; }
consteval operator+(W, int) = plus_impl;
constexpr W w{1};
static_assert(w + f<int>(6).len3!() == 7);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   -fsyntax-only -Xclang -verify %s
