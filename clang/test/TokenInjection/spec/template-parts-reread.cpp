// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// Spec 3a.2 (-fexperimental-macro-support): default arguments, the operand of
// noexcept and variable template initializers are read at the instantiation.
// One that uses a macro is kept as its tokens and read with the arguments
// known, once for each specialization that needs it.
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq int_impl(seq, seq) { return ^^{ 1 }; }
consteval seq long_impl(seq, seq) { return ^^{ 2 }; }
consteval pick!(int) = int_impl;
consteval pick!(long) = long_impl;

// A default argument.
template <class T> constexpr int d(T, int n = pick!(T{})) { return n; }
static_assert(d(0) == 1 && d(0L) == 2 && d(0, 9) == 9);

// A default argument that names an earlier parameter (unevaluated).
template <class T> constexpr int d2(T t, int n = sizeof(pick!(t))) { return n; }
static_assert(d2(0) == sizeof(int));

// The operand of noexcept.
consteval seq yes_impl(seq, seq) { return ^^{ true }; }
consteval seq no_impl(seq, seq) { return ^^{ false }; }
consteval nx!(int) = yes_impl;
consteval nx!(long) = no_impl;
template <class T> void n(T t) noexcept(nx!(t)) {}
static_assert(noexcept(n(0)) && !noexcept(n(0L)));

// A variable template's initializer.
template <class T> constexpr int v = pick!(T{}) * 10;
static_assert(v<int> == 10 && v<long> == 20);
template <class T> constexpr auto va = pick!(T{});
static_assert(va<long> == 2);

// A default argument that is never used is never read.
consteval seq fail_impl(seq, seq) { throw "never"; }
consteval fail!(...) = fail_impl;
template <class T> constexpr int unused(T, int n = fail!()) { return 0; }
static_assert(unused(0, 1) == 0);

// Without a macro they are read at the definition, as before.
template <class T> constexpr int plain(T, int n = sizeof(T)) noexcept(sizeof(T) > 1) { return n; }
static_assert(plain(0) == sizeof(int) && noexcept(plain(0)));
