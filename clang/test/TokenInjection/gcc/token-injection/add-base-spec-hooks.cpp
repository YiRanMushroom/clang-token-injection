// Converted from gcc/testsuite/g++.dg/token-injection/add-base-spec-hooks.C by dg2lit.py
// XFAIL: *
// clang: needs decorators in templates (T4-SPEC).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// add_base from an on_derived or on_class_completing metafunction run for a
// class template specialization (KNOWN_ISSUES 342), and from a decorator of
// a class or class template (341): the hooks run on the
// open specialization, before it is completed, so the base is added.

#include <meta>

using namespace std::meta;

struct Extra { int e = 9; };
struct Other { int o = 4; };

consteval decorator_result add_extra(info d) {
  add_base(d, ^^Extra);
  return keep();
}
consteval decorator_result root(info) { return on_derived(^^add_extra); }
@root struct Start { };
template <class T> struct D : Start { T t; };

consteval decorator_result add_other(info cls) {
  add_base(cls, ^^Other);
  return keep();
}
consteval decorator_result mark(info) { return on_class_completing(^^add_other); }
template <class T> struct H { @mark void f() { } T t; };

// From a decorator of the class itself (KNOWN_ISSUES 341): decorators run
// on the open class, there is no prototype.
consteval decorator_result with_extra(info c) {
  add_base(c, ^^Extra);
  return keep();
}
@with_extra struct Decorated { int z = 1; };
template <class T> @with_extra struct DecoratedT { T z = 2; };

static_assert(std::is_base_of_v<Extra, D<int>>);
static_assert(std::is_base_of_v<Extra, Decorated>);
static_assert(std::is_base_of_v<Extra, DecoratedT<int>>);
static_assert(std::is_base_of_v<Other, H<long>>);

int main() {
  D<int> d;
  H<long> h;
  if (d.e != 9 || h.o != 4)
    __builtin_abort();
}
