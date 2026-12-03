// Converted from gcc/testsuite/g++.dg/decorators/adv-replace-kinds-ok.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Adversarial round 1, rule 4: replacements of the same list entry.

#include <meta>
#include <type_traits>
using namespace std::meta;

#define REP(name, ...) consteval decorator_result name(info) { return replace(^^{ __VA_ARGS__ }); }

REP(r_class, class C1 { public: int x = 1; };)
@r_class struct C1 { int x; };				// struct -> class

REP(r_enum_class, enum class E2 : long { a, b };)
@r_enum_class enum E2 { a2, b2 };			// enum -> scoped enum

REP(r_deleted, int f3(int) = delete;)
@r_deleted int f3(int x) { return x; }			// function -> deleted function

REP(r_ref, int& v4 = *new int(4);)
@r_ref int v4 = 9;					// variable -> reference

REP(r_static_fn, static int g5() { return 5; })
struct S5 { @r_static_fn static int g5() { return 0; } };	// static -> static

REP(r_tmpl, template <class T> struct C6 { T t; long u; };)
@r_tmpl template <class T> struct C6 { T t; };		// class template -> class template

REP(r_alias, using A7 = long;)
@r_alias using A7 = int;				// alias -> alias

REP(r_union, union U8 { int a; long b; };)
@r_union union U8 { int a; };				// union -> union

static_assert(std::is_class_v<C1> && !std::is_union_v<C1>);
static_assert(std::is_scoped_enum_v<E2>);
template <class T> concept callable_f3 = requires (T t) { f3(t); };
static_assert(!callable_f3<int>);
static_assert(std::is_same_v<A7, long>);
static_assert(sizeof(C6<char>) == 2 * sizeof(long));
static_assert(sizeof(U8) == sizeof(long));

int main() {
  if (C1{}.x != 1 || v4 != 4 || S5::g5() != 5)
    __builtin_abort ();
}
