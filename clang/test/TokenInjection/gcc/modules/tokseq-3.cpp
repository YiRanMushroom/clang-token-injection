// Converted from gcc/testsuite/g++.dg/modules/tokseq-3_a.C, tokseq-3_b.C by dg2lit.py
// XFAIL: *
// clang: needs decorators, add_members, on_finalize, queue_injection across modules (T4-DEC, T4-ADD, T6-DEC).
// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t
// RUN: split-file --leading-lines %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass --precompile -Xclang -verify %t/tokseq-3_a.cppm -o %t/deco.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -c %t/deco.pcm -o %t/deco.o
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fmodule-file=deco=%t/deco.pcm %t/tokseq-3_b.cpp %t/deco.o -o %t/tokseq-3_b.out
// RUN: %t/tokseq-3_b.out

//--- tokseq-3_a.cppm
// expected-no-diagnostics
//
// Decorators exported from a module, applied in the importer to classes,
// functions and class templates; decorator macros; a class modified in
// the module (add_members, add_base, annotate; a member discarded by its
// own decorator); on_derived attached in the module; annotations of
// imported entities added in the importer; consteval blocks; a class
// template with a member consteval block instantiated in the importer.

module;
#include <meta>
export module deco;
// dg2lit: was { dg-module-cmi deco }
export using seq = std::meta::token_sequence;
using namespace std::meta;
using std::meta::info;

consteval int ndata(info c) {
  return nonstatic_data_members_of(c, access_context::unchecked()).size();
}
// decorators returning decorator_result
export consteval decorator_result add_z(info) { return add_members(^^{ int z = 3; }); }
export consteval decorator_result count(info c) {
  return add_members(^^{ static constexpr int n = \(std::meta::reflect_constant(ndata(c))); });
}
export consteval decorator_result outside(info e) {
  return define_outside(^^{ constexpr int \(id(identifier_of(e), "_out")) = 11; });
}
consteval void fin(info e) { queue_injection(^^{ constexpr int \(id(identifier_of(e), "_fin")) = 12; }); }
export consteval decorator_result finalize(info e) { return on_finalize(^^fin); }
consteval decorator_result completing_fn(info c) {
  return add_members(^^{ static constexpr bool completed = true; });
}
export consteval decorator_result completing(info) { return on_class_completing(^^completing_fn); }
consteval decorator_result def_fn(info f) {
  return define_outside(^^{ constexpr bool \(id(identifier_of(f), "_defined")) = true; });
}
export consteval decorator_result on_def(info) { return on_definition(^^def_fn); }
consteval decorator_result derived_fn(info d) {
  return add_members(^^{ static constexpr const char *registered_as = \(str_lit(display_string_of(d))); });
}
export consteval decorator_result registry_root(info) { return on_derived(^^derived_fn); }
consteval decorator_result inst_fn(info s) {
  return add_members(^^{ static constexpr int inst = \(std::meta::reflect_constant(ndata(s))); });
}
export consteval decorator_result per_inst(info) { return on_instantiation(^^inst_fn); }
consteval decorator_result dropped(info) { return discard(); }

// decorator macro
export consteval seq value_is(seq args, info target) {
  return ^^{ @outside @add_z };
}

// A class decorated / modified in the exporting module.
export struct Extra { int e = 5; virtual int ev() const { return e; } };
export @add_z @count struct Mod {
  int x = 1;
  @dropped int gone() const { return 2; }	// not a data member: adversarial round 1, rule 7
  consteval {
    add_base(^^Mod, ^^Extra);
    annotate(^^Mod, reflect_constant(42));
  }
};
export @registry_root struct Root { virtual ~Root() = default; };

// class template with member consteval block injecting per specialization
export template <class T> struct Box {
  T t;
  consteval {
    queue_injection(^^{ static constexpr int size = \(std::meta::reflect_constant((int) sizeof(T))); constexpr T twice() const { return t + t; } });
  }
};

//--- tokseq-3_b.cpp
//
//

#include <meta>
import deco;
using namespace std::meta;

@add_z @count struct A { int a; long b; };
static_assert(A::n == 3);
@outside struct B {};
static_assert(B_out == 11);
@outside int f() { return 1; }
static_assert(f_out == 11);
@completing struct C { int c; };
static_assert(C::completed);
@on_def int g();
int g() { return 2; }
static_assert(g_defined);
@finalize struct Fz {};
static_assert(Fz_fin == 12);
template <class T> @add_z struct TA { T t; };
static_assert(TA<int>{}.z == 3);
@per_inst template <class T> struct TI { T a, b; };
static_assert(TI<char>::inst == 2);
@value_is{} struct DM { int q; };
static_assert(DM_out == 11);
static_assert(DM{}.z == 3);

// the class modified in the module
// (gone, a member function since adversarial round 1 (rule 7: a
// non-static data member cannot be discarded), was discarded after
// completion: its name is unbound)
static_assert(Mod::n == 2);	// x and z (gone is a member function)
static_assert(sizeof(Mod) >= sizeof(Extra) + 2 * sizeof(int));
static_assert(is_base_of_type(^^Extra, ^^Mod));
static_assert(nonstatic_data_members_of(^^Mod, access_context::unchecked()).size() == 2);
// (An importer still finds the name gone: KNOWN_ISSUES 452.)
static_assert(annotations_of(^^Mod).size() == 1);
static_assert([: constant_of(annotations_of(^^Mod)[0]) :] == 42);

// on_derived attached in the module
struct D1 : Root {};
static_assert(D1::registered_as[0] == 'D');

// annotate of imported entities in the importer (removing an annotation is
// only for the entity's own decorators)
consteval { annotate(^^Extra, reflect_constant(7)); }
static_assert(annotations_of(^^Extra).size() == 1);

// metafunctions in a consteval block
consteval {
  if (nonstatic_data_members_of(^^A, access_context::unchecked()).size() != 3) throw "x";
  queue_injection(^^{ constexpr int from_block = 9; });
}
static_assert(from_block == 9);

// template with consteval block
static_assert(Box<int>::size == sizeof(int));
static_assert(Box<long>{3}.twice() == 6);

int main() {
  Mod m;
  if (m.ev() != 5 || m.x != 1 || m.z != 3) return 1;
  return 0;
}
