// Converted from gcc/testsuite/g++.dg/decorators/discard-class.C by dg2lit.py
// DG2LIT-MANUAL: dg-final scan-assembler-times (dump/assembler scan)
// DG2LIT-MANUAL: dg-final scan-assembler-not (dump/assembler scan)
// DG2LIT-MANUAL: dg-final scan-lang-dump (dump/assembler scan)
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// std::meta::discard: the decorated entity is processed completely (all its
// decorators, its work queue, completion, on_definition, on_finalize of it
// and of its members) and then its name is unbound from its scope.  What
// was generated meanwhile stays and may refer to the entity, which still
// exists (a complete class stays a valid type); the other decorators' work
// runs before the name is unbound and may name it.  The name may be
// declared again, here by the same result (an alias: the define_outside
// chained to discard is parsed after the name is unbound).  Friends
// declared in the class go with it.  A discarded variable is neither
// emitted nor initialized.

#include <meta>

using namespace std::meta;

// A class that exists for the side effects of its metafunctions.
struct entry { const char* name; int size; };
template <int N> struct table { entry e[N]; };
int registered = 0;

consteval void member_fin(info m) {
  // Runs (member on_finalize) before the class's name is unbound.
  queue_injection(^^{ constexpr int \(id("seen_", identifier_of(m))) = 1; });
}
consteval decorator_result watched(info) { return on_finalize(^^member_fin); }
consteval void class_fin(info cls) {
  queue_injection(^^{
      constexpr int \(id(identifier_of(cls), "_size")) = \(reflect_constant((int) size_of(cls)));
      // Refers to the class through an entity token: still valid.
      using \(id(identifier_of(cls), "_type")) = \(cls);
    });
}
consteval decorator_result spec(info) {
  return on_finalize(^^class_fin).with_next(discard());
}

@spec struct Config {
  @watched int width = 640;
  int height = 480;
  int area() const { return width * height; }	// parsed as usual
  friend int peek(Config c) { return c.width; }
};
static_assert(Config_size == 2 * sizeof(int));
static_assert(seen_width == 1);
static_assert(sizeof(Config_type) == 2 * sizeof(int));
Config_type cfg;	// the entity still exists

// The name declared again by the same result: an alias.
struct Impl { int z = 3; };
consteval decorator_result as_alias(info c) {
  return define_outside(^^{ using \(id(identifier_of(c))) = Impl; }).with_next(discard());
}
@as_alias struct S { int q; };
static_assert(sizeof(S) == sizeof(int) && S{}.z == 3);

// Several decorators returning discard: the same.
consteval decorator_result dis(info) { return discard(); }
@dis @dis struct Twice { };
struct Twice { long again; };	// a new class of that name
static_assert(sizeof(Twice) == sizeof(long));

// The other decorators' work runs before the name is unbound, so it may
// name the class; only the define_outside chained to discard comes after.
consteval decorator_result helper(info) {
  return define_outside(^^{ inline int use(Named*) { return sizeof(Named); } });
}
consteval void named_fin(info) {
  queue_injection(^^{ static_assert(sizeof(Named) == sizeof(int)); });
}
consteval decorator_result late(info) { return on_finalize(^^named_fin); }
@dis @helper @late struct Named { int x; };
int named_size = use(nullptr);

// A variable: not emitted, not initialized.
int counter = 0;
int bump() { return ++counter; }
@dis int dropped_var = bump();
long dropped_var = 5;		// a new variable of that name

// A function: processed, then unbound.
@dis inline int helper() { return 1; }
long helper() { return 2; }

int main() {
  if (counter != 0 || dropped_var != 5 || helper() != 2)
    return 1;
  if (cfg.width != 640 || cfg.area() != 640 * 480)
    return 2;
  if (named_size != sizeof(int))
    return 3;
}
// The old variable is not emitted.
// dg2lit: was { dg-final { scan-assembler-times "\\ndropped_var:" 1 } }
// dg2lit: was { dg-final { scan-assembler-not "_Z4peek6Config" } }
// dg2lit: was { dg-final { scan-lang-dump "op:discard spec -> Config" "injection" } }
