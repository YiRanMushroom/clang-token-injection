// Converted from gcc/testsuite/g++.dg/decorators/exit-variable-remove.C by dg2lit.py
// DG2LIT-MANUAL: dg-final scan-assembler-times (dump/assembler scan)
// REQUIRES: token-injection-run
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// Decorators on variables (ported from the prototype model): @registered
// keeps the variable and defines a registration entry for it; @widened
// removes the variable at its first declaration and declares another one of
// the same name with define_outside (namespace scope; a static data member
// with remove + add_members).  A removed variable is neither initialized nor
// emitted.  (The original's block-scope variable is not ported: block-scope
// variables cannot be removed.)

#include <meta>
#include <cstdio>
#include <cstring>

using namespace std::meta;

struct entry {
  const char* name;
  int* value;
  entry* next;
  static inline entry* head = nullptr;
  entry(const char* n, int* v) : name(n), value(v), next(head) { head = this; }
};

consteval decorator_result registered(info v) {
  auto name = identifier_of(v);
  return define_outside(^^{
    inline entry \id("reg_", name){\(str_lit(name)), &\id(name)};
  });
}

int initializations = 0;
int counted() { return ++initializations; }

@registered int verbose = 1;
@registered int level = counted() + 2;      // counted() runs once

// A static data member is replaced from its class's work queue: the
// member's decorator marks it, the class's queue replaces what is marked.
struct widen_tag { };
consteval decorator_result widen_marked(info cls) {
  token_sequence ts;
  for (info m : static_data_members_of(cls, access_context::unchecked()))
    if (!annotations_of_with_type(m, ^^widen_tag).empty()) {
      remove(m);
      ts += ^^{ static long \id(identifier_of(m)); };
    }
  return add_members(ts);
}

// The decorator sees the variable's type and name.
consteval decorator_result widened(info v) {
  if (type_of(v) != ^^int) throw "not an int";
  if (is_static_member(v)) {
    annotate(v, reflect_constant(widen_tag{}));
    return on_class_completing(^^widen_marked);
  }
  remove(v);
  return define_outside(^^{ long \id(identifier_of(v)) = 1L << 40; });
}
@widened int big = 0;
static_assert(sizeof(big) == sizeof(long));
@widened int big2 = counted();	// the removed variable's initializer does not run

namespace ns { @widened int nsv = 1; }
static_assert(sizeof(ns::nsv) == sizeof(long));

// A variable template (decorator before the template-head).
consteval decorator_result to_long(info t) {
  remove(t);
  return define_outside(^^{ template <class T> constexpr long \id(identifier_of(t)) = sizeof(T) * 100; });
}
@to_long template <class T> constexpr int vt = 1;
static_assert(vt<int> == 400);

struct Config {
  // A static data member.
  @widened static int limit;
};
long Config::limit = 7;

int main() {
  int n = 0;
  for (entry* e = entry::head; e; e = e->next) {
    std::printf("%s=%d\n", e->name, *e->value);
    ++n;
  }
  if (n != 2 or verbose != 1 or level != 3) __builtin_abort();
  if (initializations != 1) __builtin_abort();
  if (big != (1L << 40) or big2 != (1L << 40) or Config::limit != 7)
    __builtin_abort();
  if (ns::nsv != (1L << 40)) __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end
// Each variable is emitted once (as the new variable).
// dg2lit: was { dg-final { scan-assembler-times "\\n_?big:" 1 } }
// dg2lit: was { dg-final { scan-assembler-times "\\n_?big2:" 1 } }

// dg-output of the original test:
// CHECK: level=3{{.*}}
verbose=1
