// Converted from gcc/testsuite/g++.dg/decorators/replace-discard.C by dg2lit.py
// DG2LIT-MANUAL: dg-final scan-assembler-not (dump/assembler scan)
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// std::meta::replace followed by discard, and what a replacement inherits.
// - `@rep @dis D': rep replaces D by D'; dis had not run and runs on D',
//   which is then processed completely and unbound at the end.
// - A replacement that carries its own discard.
// - on_derived and on_definition queued before the replace go to the new
//   class / function.
// - Friends first declared in a replaced class go with it: a hidden friend
//   it defined is not found and not emitted.
// - decorator_result::kind is the scoped enumeration
//   std::meta::decorator_action.

#include <meta>
#include <type_traits>

using namespace std::meta;

static_assert(std::is_same_v<decltype(decorator_result{}.kind), decorator_action>);
static_assert(std::is_scoped_enum_v<decorator_action>);
static_assert(keep().kind == decorator_action::keep);
static_assert(add_members(^^{ }).kind == decorator_action::add_members);
static_assert(define_outside(^^{ }).kind == decorator_action::define_outside);
static_assert(on_finalize(^^int).kind == decorator_action::on_finalize);
static_assert(on_instantiation(^^int).kind == decorator_action::on_instantiation);
static_assert(on_class_completing(^^int).kind == decorator_action::on_class_completing);
static_assert(on_definition(^^int).kind == decorator_action::on_definition);
static_assert(on_derived(^^int).kind == decorator_action::on_derived);
static_assert(replace(^^{ }).kind == decorator_action::replace);
static_assert(discard().kind == decorator_action::discard);

// replace, then discard of the replacement.
consteval void record(info cls) {
  queue_injection(^^{
      constexpr int \(id(identifier_of(cls), "_fields"))
	= \(reflect_constant((int) nonstatic_data_members_of(cls, access_context::unchecked()).size()));
      using \(id(identifier_of(cls), "_t")) = \(cls);
    });
}
consteval decorator_result dis(info) {
  return on_finalize(^^record).with_next(discard());
}
consteval decorator_result rep(info cls) {
  return replace(^^{ struct \(id(identifier_of(cls))) { int a, b, c; }; });
}
@rep @dis struct D { int only; };
static_assert(D_fields == 3);			// record ran on D'
static_assert(sizeof(D_t) == 3 * sizeof(int));
struct D { char again; };			// the name is free again
static_assert(sizeof(D) == 1);

// A replacement that carries its own discard (and an alias of the name).
struct Impl { long z; };
consteval decorator_result to_alias(info cls) {
  return replace(^^{
      @dis struct \(id(identifier_of(cls))) { int x; };
      using \(id(identifier_of(cls), "_impl")) = Impl;
    });
}
@to_alias struct E { };
static_assert(E_fields == 1);
static_assert(sizeof(E_impl) == sizeof(long));
using E = Impl;					// the name is free again

// on_derived and on_definition queued before the replace go to the new
// entity.
consteval void derived_hook(info cls) {
  queue_injection(cls, ^^{ static constexpr bool derived_seen = true; });
}
consteval decorator_result watch_derived(info) { return on_derived(^^derived_hook); }
consteval decorator_result rebase(info cls) {
  return replace(^^{ struct \(id(identifier_of(cls))) { virtual ~\(id(identifier_of(cls)))() = default; }; });
}
@watch_derived @rebase struct Base { };
struct Derived : Base { };
static_assert(Derived::derived_seen);
static_assert(std::has_virtual_destructor_v<Base>);

consteval void defined(info fn) {
  queue_injection(^^{ constexpr bool \(id(identifier_of(fn), "_defined")) = \(reflect_constant(return_type_of(fn) == ^^long)); });
}
consteval decorator_result at_definition(info) { return on_definition(^^defined); }
consteval decorator_result widen(info fn) {
  return replace(^^{ long \(id(identifier_of(fn)))(long v) { return v + 1; } });
}
@at_definition @widen int inc(int v) { return v + 1; }
static_assert(inc_defined);

// Friends of the replaced class go with it.
consteval decorator_result plain(info cls) {
  return replace(^^{ struct \(id(identifier_of(cls))) { int v; }; });
}
@plain struct F {
  int v;
  friend int peek(F f) { return f.v; }
};
template <class T> concept peekable = requires (T t) { peek(t); };
static_assert(!peekable<F>);

int main() {
  if (inc(1L << 40) != (1L << 40) + 1)
    return 1;
  D d { 'x' };
  F f { 3 };
  return d.again == 'x' && f.v == 3 ? 0 : 2;
}
// dg2lit: was { dg-final { scan-assembler-not "_Z4peek1F" } }
