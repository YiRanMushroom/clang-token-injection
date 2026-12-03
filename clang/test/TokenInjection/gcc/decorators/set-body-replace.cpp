// Converted from gcc/testsuite/g++.dg/decorators/set-body-replace.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// std::meta::set_body replaces a body: return type deduction sees the new
// body; a function-try-block; a member function declared without a
// definition in a class being defined gets one (in-class, inline); a
// consteval block in the class body and an on_class_completing
// metafunction set bodies of members whose bodies have not been parsed;
// is_open follows.

#include <meta>
#include <type_traits>

using info = std::meta::info;
using namespace std::meta;

consteval decorator_result returns_long(info f) {
  set_body(f, ^^{ { return 40L + 2; } });
  return keep();
}

@returns_long auto deduced() { return 0; }
static_assert(std::is_same_v<decltype(deduced()), long>);

consteval decorator_result guarded(info f) {
  set_body(f, ^^{ try { throw 1; } catch (int i) { return i + 9; } });
  return keep();
}

@guarded int g() { return 0; }

consteval decorator_result define_it(info f) {
  if (!is_open(f)) throw "not open";
  set_body(f, ^^{ { return 7; } });
  return keep();
}

// A member function's body is changed by its own decorator (a class
// decorator, its work queue or a consteval block may only add).
consteval decorator_result body5(info f) {
  if (!is_open(f)) throw "early";
  set_body(f, ^^{ { return 5; } });
  return keep();
}
consteval decorator_result body11(info f) {
  set_body(f, ^^{ { return 11; } });
  return keep();
}

struct T {
  @define_it int declared();
  @body5 int early() { return 1; }
  @body11 int late() { return 2; }
};

static_assert(!is_open(^^T));
static_assert(!is_open(^^T::early));
static_assert(!is_open(^^deduced));

int main() {
  if (deduced() != 42) __builtin_abort();
  if (g() != 10) __builtin_abort();
  T t;
  if (t.declared() != 7 || t.early() != 5 || t.late() != 11)
    __builtin_abort();
}
