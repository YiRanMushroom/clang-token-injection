// Converted from gcc/testsuite/g++.dg/decorators/per-inst-inject-outside.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Without -fdecorator-eager-instantiation, a decorator that runs per
// instantiation of a class template may inject outside its own class
// (user decision of 2026-12-02): define_outside into the namespace of the
// class or a given one, and queue_injection into a namespace (the default
// target or an explicit one) from an on_finalize metafunction.  The entity
// is declared at the instantiation; code after it uses it.  When that
// happens is the program's responsibility (IFNDR if a program depends on
// an instantiation changing an unrelated entity).

#include <meta>

using namespace std::meta;

template <class T> constexpr int sz = 0;
namespace target { template <class T> constexpr int tagged = 0; }

// define_outside after the template-head, into the class's namespace and
// into a given one.
consteval decorator_result out(info cls) {
  return define_outside(^^{ template <> constexpr int sz<\(cls)> = sizeof(\(cls)); })
	   .with_next(define_outside(^^{ template <> constexpr int tagged<\(cls)> = 7; }, ^^target));
}
template <class T> @out struct Q { T v[2]; };

// define_outside from on_instantiation.
consteval decorator_result per_spec(info cls) {
  return define_outside(^^{ template <> constexpr int sz<\(cls)> = 200; });
}
consteval decorator_result attach(info) { return on_instantiation(^^per_spec); }
@attach template <class T> struct S { T v; };

// queue_injection into a namespace from an on_finalize metafunction: the
// default target and an explicit namespace.
template <class T> constexpr int fin = 0;
namespace other { template <class T> constexpr int fin2 = 0; }
consteval void inject_fin(info cls) {
  queue_injection(^^{ template <> constexpr int fin<\(cls)> = 1 + sizeof(\(cls)); });
  queue_injection(^^other, ^^{ template <> constexpr int fin2<\(cls)> = 3; });
}
consteval decorator_result inject(info) { return on_finalize(^^inject_fin); }
template <class T> @inject struct P { T v; };

Q<char> qc;
Q<int> qi;
S<char> sc;
P<short> ps;
P<long> pl;

static_assert(sz<Q<char>> == 2 && sz<Q<int>> == 2 * sizeof(int));
static_assert(target::tagged<Q<char>> == 7 && target::tagged<Q<int>> == 7);
static_assert(sz<S<char>> == 200);
static_assert(fin<P<short>> == 1 + sizeof(short) && fin<P<long>> == 1 + sizeof(long));
static_assert(other::fin2<P<short>> == 3 && other::fin2<P<long>> == 3);
