// Converted from gcc/testsuite/g++.dg/decorators/merge6-eager-define-outside.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// clang: runs without -fdecorator-eager-instantiation, which Clang does not have: a
// per-instantiation decorator may inject outside its class by default (user
// decision of 2026-12-02, GCC 3394266a553).
// expected-no-diagnostics
// With -fdecorator-eager-instantiation, define_outside from a decorator of a
// specialization (written after the template-head, an on_finalize on it, or
// attached by on_instantiation) injects into the namespace of the class or
// into the given one, once per specialization (decorator-grammar with
// annotate's flag); add_members and annotate from on_instantiation change
// only the specialization itself and need no flag.  on_instantiation runs
// on the specialization while it is open (open-entity): it counts the
// data members declared so far, it cannot ask for the size.

#include <meta>

using namespace std::meta;

template <class T> constexpr int sz = 0;
namespace target { template <class T> constexpr int tagged = 0; }

// After the template-head.
consteval decorator_result out(info cls) {
  return define_outside(^^{ template <> constexpr int sz<\(cls)> = sizeof(\(cls)); })
	   .with_next(define_outside(^^{ template <> constexpr int tagged<\(cls)> = 7; }, ^^target));
}
template <class T> @out struct Q { T v[2]; };

// A then of a decorator after the template-head.
consteval decorator_result out3(info cls) {
  return define_outside(^^{ template <> constexpr int sz<\(cls)> = 100 + sizeof(\(cls)); });
}
consteval decorator_result run_out3(info) { return on_finalize(^^out3); }
template <class T> @run_out3 struct R { T v; };

// Attached by on_instantiation, with add_members and annotate.
struct tag { int v; };
consteval decorator_result per_spec(info cls) {
  annotate(cls, reflect_constant(tag{(int) nonstatic_data_members_of
				      (cls, access_context::unchecked ()).size ()}));
  return add_members(^^{ static constexpr int added = 1; })
	   .with_next(define_outside(^^{ template <> constexpr int sz<\(cls)> = 200; }));
}
consteval decorator_result attach(info) { return on_instantiation(^^per_spec); }
@attach template <class T> struct S { T v; };

// add_members after the template-head names the specialization (the
// decorator runs on the open specialization): a hidden friend.
consteval decorator_result self(info cls) {
  return add_members(^^{ friend constexpr int self_size(const \(cls)&) { return sizeof(\(cls)); } });
}
template <class T> @self struct F { T v[3]; };
static_assert(self_size(F<char>{}) == 3 && self_size(F<int>{}) == 3 * sizeof(int));

Q<char> qc;
Q<int> qi;
R<short> rs;
S<char> sc;

static_assert(sz<Q<char>> == 2 && sz<Q<int>> == 2 * sizeof(int));
static_assert(target::tagged<Q<char>> == 7 && target::tagged<Q<int>> == 7);
static_assert(sz<R<short>> == 100 + sizeof(short));
static_assert(sz<S<char>> == 200 && S<char>::added == 1);
static_assert(extract<tag>(annotations_of_with_type(^^S<char>, ^^tag)[0]).v == 1);
