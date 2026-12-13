// recon/spec/behavior.md 10.5, 12.4 (FIX-10-5-LOCAL-INIT-AT-INSTANTIATION): the decorator of a local
// variable of a templated function, run for each specialization, may give it its initializer with
// set_initializer: the decorators run before the initializer is instantiated; the given tokens see the
// names visible at the variable (parameters, earlier locals, the template parameters). In a block and
// in the statement places of 7.5 alike.
// expected-no-diagnostics

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;
consteval decorator_result si(info v) { set_initializer(v, ^^{ = 42 }); return keep(); }
consteval decorator_result su(info v) { set_initializer(v, ^^{ = k + p + (int)sizeof(T) }); return keep(); }
consteval decorator_result rl(info v) { return replace(^^{ long \(id(identifier_of(v))) = 7; }); }
// With a written initializer, without one; given code that uses names visible there.
template <class T> constexpr int c1() { @si int x = 1; return x; }
template <class T> constexpr int c2() { @si int x; return x; }
template <class T> constexpr int c3(int p) { int k = 10; @su int x = 1; return x; }
// The statement places of 7.5; a generic lambda; a replaced variable is not initialized.
template <class T> constexpr int c4() { for (@si int i = 1; ;) return i; }
template <class T> constexpr int c5() { if (@si T e = 1) return e; return 0; }
template <class T> constexpr int c6() { switch (@si T e = 1; e) { default: return e; } }
template <class T> constexpr int c7(int p) { int k = 10; if (@su int e = 1; true) return e; return 0; }
template <class T> constexpr int c8() { return [](auto) { @si int x = 1; return x; }(0); }
template <class T> constexpr int c9() { @rl int x = 1; return sizeof(x) + x; }
static_assert(c1<int>() == 42 && c2<int>() == 42 && c3<int>(5) == 19);
static_assert(c4<int>() == 42 && c5<int>() == 42 && c6<int>() == 42 && c7<int>(5) == 19);
static_assert(c8<int>() == 42 && c9<int>() == 15);
