// Converted from gcc/testsuite/g++.dg/decorators/exit-variable.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// X2 decorators round 2 exit — @registered on variables: the decorator runs on the real variable after its init-declarator (its initializer runs once, for the variable) and emits a registration entry with define_outside (namespace scope, static data member); the version that changes the variable's type is exit-variable-needs-remove.C

#include <meta>
#include <cstdio>
#include <cstring>

struct entry {
  const char* name;
  int* value;
  entry* next;
  static inline entry* head = nullptr;
  entry(const char* n, int* v) : name(n), value(v), next(head) { head = this; }
};

// The decorator sees the variable's type and name.
consteval std::meta::decorator_result registered(std::meta::info v) {
  if (not is_variable(v) or type_of(v) != ^^int) throw "not an int variable";
  auto name = identifier_of(v);
  return std::meta::define_outside(^^{
    inline entry \(std::meta::id("reg_", name)){\(std::meta::str_lit(name)), &\(v)};
  });
}

int initializations = 0;
int counted() { return ++initializations; }

@registered int verbose = 1;
@registered int level = counted() + 2;      // counted() runs once

struct Config {
  // A static data member: the entry goes to the namespace enclosing the
  // class, after the class.
  @registered static int limit;
};
int Config::limit = 7;

int main() {
  int n = 0;
  for (entry* e = entry::head; e; e = e->next) {
    std::printf("%s=%d\n", e->name, *e->value);
    ++n;
  }
  if (n != 3 or verbose != 1 or level != 3) __builtin_abort();
  if (initializations != 1) __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: limit=7{{.*}}
level=3{{.*}}
verbose=1
