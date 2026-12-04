// Converted from gcc/testsuite/g++.dg/decorators/decorator-macro.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// Decorator macros (user decision): a consteval function
// token_sequence m (token_sequence args, info target) after @, with or
// without !, gets the bracketed tokens unparsed and the entity of the
// declaration (open-entity design: the real entity, when the decorators
// run); its expansion takes its place among the decorators and is
// expanded again until only metafunction decorators are left; attributes
// in an expansion apply to the entity.

#include <meta>
#include <string_view>

using namespace std::meta;
using seq = token_sequence;
using info = std::meta::info;

consteval decorator_result same(info) { return keep(); }

// The constant NAME_value is set by the tokens of the macro.
consteval seq value_is(seq args, info target) {
  return ^^{ @(make(\(args))) };
}
struct Maker {
  int k;
  consteval decorator_result operator()(info p) const {
    return define_outside(^^{ constexpr int \(id(identifier_of(p), "_value")) = \(std::meta::reflect_constant(k)); });
  }
};
consteval Maker make(int k) { return Maker{k}; }

namespace ns {
  consteval seq twice(seq, info) { return ^^{ @same @same }; }
  template <int N>
  consteval seq add(seq, info target) {
    // target is the entity of the declaration.
    return ^^{ @(make(\(std::meta::reflect_constant(N)) + \(reflect_constant
				   ((int) identifier_of(target).size())))) };
  }
}
consteval seq nothing(seq, info) { return ^^{ }; }
consteval seq attrs(seq, info) { return ^^{ [[nodiscard]] @same }; }
consteval seq nested(seq args, info) { return ^^{ @value_is{\(args)} }; }

// A struct decorator spelled like a decorator macro call.
struct S {
  int x;
  consteval decorator_result operator()(info p) const {
    return define_outside(^^{ constexpr int \(id(identifier_of(p), "_value")) = \(std::meta::reflect_constant(x)); });
  }
};

@value_is{1} int a();
@value_is!(2) int b();
@value_is[3] int c();
@ns::twice int d() { return 4; }
@ns::add<10> int e();              // 10 + size of "e"
@nothing int f() { return 6; }
@nothing{ ignored tokens } @same int g() { return 7; }
@attrs int h() { return 8; }
@nested{9} int i();
@S{.x = 10} int j();
static_assert(a_value == 1 && b_value == 2 && c_value == 3 && e_value == 11
	      && i_value == 9 && j_value == 10);

// Order: written after expansion r1, r2, v2, v1; all apply in that order
// (the order written): r2 sees what r1 annotated; the on_finalize
// metafunctions run in the order they were attached (v2 then v1: v1
// checks that v2 ran).
struct step { int n; };
consteval decorator_result r1(info p) {
  annotate(p, reflect_constant(step{1}));
  return keep();
}
consteval decorator_result r2(info p) {
  if (annotations_of(p).size() != 1) throw "r1 has not run";
  annotate(p, reflect_constant(step{2}));
  return keep();
}
consteval void v2_fin(info) { queue_injection(^^{ constexpr int v2_ran = 2; }); }
consteval decorator_result v2(info) { return on_finalize(^^v2_fin); }
consteval void v1_fin(info) {
  queue_injection(^^{ static_assert(v2_ran == 2); constexpr int v1_ran = 1; });
}
consteval decorator_result v1(info) { return on_finalize(^^v1_fin); }
consteval void v3_fin(info) { }
consteval decorator_result v3(info) { return on_finalize(^^v3_fin); }
consteval seq order_m(seq, info) { return ^^{ @r2 @v2 }; }
consteval seq late_void(seq, info) { return ^^{ @v3 }; }
@r1 @order_m{} @v1 constexpr int ordered() { return 0; }
static_assert(annotations_of(^^ordered).size() == 2
	      && extract<step>(annotations_of(^^ordered)[1]).n == 2);
static_assert(v1_ran == 1);
@r1 @late_void{} constexpr int nw() { return 4; }
static_assert(annotations_of(^^nw).size() == 1);

int main() {
  h(); // expected-warning {{ignoring return value}}
  if (d() != 4 || f() != 6 || g() != 7 || ordered() != 0 || nw() != 4)
    __builtin_abort ();
}
