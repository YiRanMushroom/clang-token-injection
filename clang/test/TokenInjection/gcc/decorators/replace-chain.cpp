// Converted from gcc/testsuite/g++.dg/decorators/replace-chain.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// std::meta::replace in a chain of decorators.  Decorators apply in the
// order written, so in `@a @b @c D' with b replacing D by D', a has run on
// D and c has not run yet.  The result is the same as if `@c D'' had been
// written, with the operations a queued (on_finalize, on_class_completing,
// define_outside, ...) applied to D'.  What a added to D directly
// (add_members) is in D, which b sees; it goes over to D' as well (spec
// 11.2, b195062).  The decorators that had
// not run come first on D', then those written in the replacement text
// (spec 11.2).  A replacement may declare other things after the replaced
// entity.

#include <meta>
#include <string>

using namespace std::meta;

consteval std::size_t fields(info c) {
  return nonstatic_data_members_of(c, access_context::unchecked()).size();
}

// a: queues work for the class and adds a member to D.
consteval void a_fin(info cls) {
  queue_injection(^^{ constexpr int \(id(identifier_of(cls), "_fin")) = \(reflect_constant((int) fields(cls))); });
}
consteval void a_completing(info cls) {
  queue_injection(cls, ^^{ int from_a_queue = 5; });
}
consteval decorator_result a(info) {
  return add_members(^^{ int from_a; })
    .with_next(on_finalize(^^a_fin))
    .with_next(on_class_completing(^^a_completing))
    .with_next(define_outside(^^{ constexpr int a_outside = 1; }));
}
// b: replaces the class; it sees from_a.
consteval decorator_result b(info cls) {
  int seen = fields(cls);
  return replace(^^{
      struct \(id(identifier_of(cls))) { int x = \(std::meta::reflect_constant(seen)); int y; };
      constexpr int after_replacement = 2;
    });
}
// c: runs on the new class.
consteval decorator_result c(info) {
  return add_members(^^{ int from_c = 7; });
}

@a @b @c struct D { int only; };

// D' = { x, y } + from_a (carried over) + from_c (c runs at once on D') +
// from_a_queue (a's queued on_class_completing, in the work queue after the
// decorators).
static_assert(fields(^^D) == 5);
static_assert(D{}.x == 2);			// only, from_a
static_assert(D_fin == 5);			// a's on_finalize on D'
static_assert(a_outside == 1 && after_replacement == 2);

// The same as writing `@c D'' with a's operations transferred.
struct E { int x = 2; int y; int from_a; int from_c = 7; int from_a_queue = 5; };
static_assert(sizeof(D) == sizeof(E));

// Decorators written in the replacement run after those that had not run.
consteval decorator_result mark(info) { return add_members(^^{ static constexpr int marked = 1; }); }
consteval decorator_result count_marked(info cls) {
  bool m = false;
  for (info x : members_of(cls, access_context::unchecked()))
    if (has_identifier(x) && identifier_of(x) == "marked")
      m = true;
  if (m) throw "mark ran before count_marked";
  return keep();
}
consteval decorator_result rewrite(info cls) {
  return replace(^^{ @mark struct \(id(identifier_of(cls))) { }; });
}
@rewrite @count_marked struct F { int z; };
static_assert(F::marked == 1);

// Replacing twice: the second replace comes from a decorator that had not
// run when the first replaced.
consteval decorator_result to_long(info cls) {
  return replace(^^{ struct \(id(identifier_of(cls))) { long v; }; });
}
consteval decorator_result to_int(info cls) {
  return replace(^^{ struct \(id(identifier_of(cls))) { int v; }; });
}
@to_int @to_long struct G { char v; };
static_assert(sizeof(G) == sizeof(long));

// A function: a's on_finalize goes to the new function.
consteval void f_fin(info f) {
  queue_injection(^^{ constexpr bool \(id(identifier_of(f), "_seen_long")) = \(reflect_constant(return_type_of(f) == ^^long)); });
}
consteval decorator_result f_a(info) { return on_finalize(^^f_fin); }
consteval decorator_result f_b(info f) {
  return replace(^^{ long \(id(identifier_of(f)))(long v) { return v * 2; } });
}
@f_a @f_b int twice(int v) { return v + v; }
static_assert(twice_seen_long);

int main() {
  D d;
  if (d.x != 2 || d.from_a_queue != 5 || d.from_c != 7)
    return 1;
  if (twice(1L << 40) != 1L << 41)
    return 2;
}
