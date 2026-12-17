// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// SPEC-WELLFORMED-IN-DECORATOR: spec 2.7 (P3294 968143d, user, review [3.7]):
// is_well_formed and try_queue_injection in a decorator or a hook are
// errors: what queue_injection queues there goes to a place that does not
// exist yet, so there is nothing to check against.
#include <meta>
using namespace std::meta;

consteval decorator_result chk(info) {
  bool ok = is_well_formed(^^{ int q = 1; }); // expected-error {{is_well_formed}}
  return define_outside(^^{ constexpr bool chk_ok = \(reflect_constant(ok)); });
}
@chk int v_decl = 1;

consteval decorator_result tq(info) {
  try_queue_injection({^^{ int r = 1; }}); // expected-error {{try_queue_injection}}
  return {};
}
@tq int w_decl = 1;
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify %s
