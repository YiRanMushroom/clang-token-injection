// Converted from gcc/testsuite/g++.dg/decorators/decorator-result.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators %s -o %t
// RUN: %t
// Structured decorator results (user decision): std::meta::decorator_result
// with keep / add_members / define_outside / on_finalize, chained with
// with_next.  Decorators run on the open entity and every operation takes
// effect at once: members added are seen by the next decorator (open-entity
// design; the redefine cases are in decorator-result-needs-remove.C).

#include <meta>

using namespace std::meta;

consteval std::size_t fields(info c) {
  return nonstatic_data_members_of(c, access_context::unchecked()).size();
}

// A chain of three results.
consteval decorator_result three(info p) {
  return add_members(^^{ int a = 1; })
	   .with_next(add_members(^^{ int b = 2; }))
	   .with_next(define_outside(^^{ constexpr int three_after = sizeof(Three); }));
}
@three struct Three { };
static_assert(three_after == 2 * sizeof(int));

// add_members is seen by the next decorator, not by the previous one.
consteval decorator_result addm(info) { return add_members(^^{ int y = 4; }); }
consteval decorator_result count(info p) {
  return add_members(^^{ static constexpr int count = \(reflect_constant((int) fields(p))); });
}
@addm @count struct C1 { int a; };
@count @addm struct C2 { int a; };
static_assert(C1::count == 2 && fields(^^C1) == 2);
static_assert(C2::count == 1 && fields(^^C2) == 2);

// keep.
consteval decorator_result keeper(info) { return keep(); }
@keeper @keeper int k() { return 5; }

// on_finalize runs on the final entity; an on_finalize metafunction may return another on_finalize.
consteval decorator_result t2(info e) {
  return define_outside(^^{ static_assert(t1_ran == 1); constexpr int t2_ran = 2; });
}
consteval decorator_result t1(info e) {
  return define_outside(^^{ constexpr int t1_ran = 1; constexpr bool t1_saw = \(reflect_constant(is_complete_type(e))); })
	   .with_next(on_finalize(^^t2));
}
consteval decorator_result later(info) { return on_finalize(^^t1); }
@later struct L { int v; };
static_assert(t1_saw && t2_ran == 2);

int main() {
  Three t;
  C2 c;
  if (t.a != 1 || t.b != 2 || c.y != 4 || k() != 5)
    __builtin_abort ();
}
