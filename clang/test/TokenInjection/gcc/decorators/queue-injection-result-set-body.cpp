// Converted from gcc/testsuite/g++.dg/decorators/queue-injection-result-set-body.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// queue_injection in a decorator (every decorator returns a result): queue_injection (ts) is define_outside (ts) (right after the final declaration, in the namespace enclosing it), queue_injection (ns, ts) is define_outside (ts, ns), queue_injection (cls, ts) for the decorated class is add_members (ts); also with set_body (open-entity: the function keeps its declaration, its body is replaced) and in a decorator macro

#include <meta>

using namespace std::meta;

namespace other { }

// The body is replaced, the queued tokens follow the declaration (they may
// name the function).
consteval decorator_result twice(info f) {
  queue_injection(^^{ int call_twice() { return 2 * \(id(identifier_of(f)))(); } });
  set_body(f, ^^{ { return 21; } });
  return keep();
}

// keep, and the queued tokens (into the enclosing namespace and into
// another one) follow the declaration.
consteval decorator_result counted(info v) {
  queue_injection(^^{ constexpr int \(id("counted_", identifier_of(v))) = 1; });
  queue_injection(^^other, ^^{ constexpr int in_other = 2; });
  return keep();
}

// queue_injection into the decorated class: add_members.
consteval decorator_result with_size(info cls) {
  queue_injection(cls, ^^{ static constexpr int size = 3; });
  return keep();
}

// In a decorator, queue_injection(tokens) is define_outside (spec 9.2).
consteval decorator_result noted(info target) {
  queue_injection(^^{ constexpr bool \(id("noted_", identifier_of(target))) = true; });
  return keep();
}

namespace lib {
  @twice int f() { return 0; }
  @counted int v = 7;
  @with_size struct S { int a; };
  @noted int w;
}

static_assert(lib::S::size == 3);
static_assert(lib::counted_v == 1);   // in lib, the namespace of v
static_assert(other::in_other == 2);
static_assert(lib::noted_w);

int main() {
  if (lib::f() != 21 || lib::call_twice() != 42 || lib::v != 7)
    __builtin_abort();
}
