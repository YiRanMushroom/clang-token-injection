// Converted from gcc/testsuite/g++.dg/decorators/exit-variable-replace.C by dg2lit.py
// DG2LIT-MANUAL: dg-final scan-assembler-times (dump/assembler scan)
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// Decorators on variables: @registered keeps the variable and defines a
// registration entry for it; @widened replaces the variable
// (std::meta::replace) by another one of the same name (namespace scope, a
// static data member, a variable template decorated before its
// template-head).  A replaced variable is neither initialized nor emitted.
// (Block-scope variables are not decorated with replacements here.)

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
    inline entry \(id("reg_", name)){\(str_lit(name)), &\(id(name))};
  });
}

int initializations = 0;
int counted() { return ++initializations; }

@registered int verbose = 1;
@registered int level = counted() + 2;      // counted() runs once

// The decorator sees the variable's type and name.
consteval decorator_result widened(info v) {
  if (type_of(v) != ^^int) throw "not an int";
  // A static data member is replaced by a member declaration.
  if (is_static_member(v))
    return replace(^^{ static long \(id(identifier_of(v))); });
  return replace(^^{ long \(id(identifier_of(v))) = 1L << 40; });
}
@widened int big = 0;
static_assert(sizeof(big) == sizeof(long));
@widened int big2 = counted();	// the replaced variable's initializer does not run

namespace ns { @widened int nsv = 1; }
static_assert(sizeof(ns::nsv) == sizeof(long));

// A variable template (decorator before the template-head).
consteval decorator_result to_long(info t) {
  return replace(^^{ template <class T> constexpr long \(id(identifier_of(t))) = sizeof(T) * 100; });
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
