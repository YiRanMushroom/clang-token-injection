// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-new-constant-interpreter -fsyntax-only -fdump-lang-injection=stdout %s | FileCheck %s --match-full-lines --strict-whitespace

// The expansion log (-fdump-lang-injection) shows what decorators produce:
// a record for the run of a decorator on the entity it decorates, and one
// level deeper what it did while it ran and each operation of its result,
// op:<action>, with its tokens (the GCC implementation's format).

#include <meta>
using namespace std::meta;

// CHECK:;; -fdump-lang-injection, format 1

consteval decorator_result twice(info f) {
  return replace(^^{ constexpr int g() { return 2 * 21; } });
}
@twice constexpr int g() { return 1; }
// CHECK-NEXT:#1 decorator twice -> g at {{.*}}decorator-results.cpp:[[@LINE-1]]:2
// CHECK-NEXT:  #2 op:replace twice -> g at {{.*}}decorator-results.cpp:[[@LINE-2]]:2
// CHECK-NEXT:    | constexpr int g() {
// CHECK-NEXT:    |   return 2 * 21;
// CHECK-NEXT:    | }

// A decorator of the tokens of a declaration: there is no entity yet.
consteval decorator_result on_tokens(token_sequence t) {
  return replace(t + ^^{ constexpr int h_extra = 5; });
}
@on_tokens constexpr int h = 3;
// CHECK-NEXT:#3 decorator on_tokens at {{.*}}decorator-results.cpp:[[@LINE-1]]:2
// CHECK-NEXT:  #4 op:replace on_tokens at {{.*}}decorator-results.cpp:[[@LINE-2]]:2
// CHECK-NEXT:    | constexpr int h = 3;
// CHECK-NEXT:    | constexpr int h_extra = 5;

// What the decorator did while it ran, then its result.
consteval decorator_result outside(info c) {
  annotate(c, reflect_constant(4));
  return define_outside(^^{ int moved = 1; });
}
@outside struct S {};
// CHECK-NEXT:#5 decorator outside -> S at {{.*}}decorator-results.cpp:[[@LINE-1]]:2
// CHECK-NEXT:  #6 annotate outside -> S at {{.*}}decorator-results.cpp:[[@LINE-5]]:3
// CHECK-NEXT:    | {{\[\[=4\]\]}}
// CHECK-NEXT:  #7 op:define_outside outside -> S at {{.*}}decorator-results.cpp:[[@LINE-4]]:2
// CHECK-NEXT:    | int moved = 1;
consteval decorator_result rebody(info f) {
  set_body(f, ^^{ { return 9; } });
  return keep();
}
@rebody constexpr int k() { return 1; }
// CHECK-NEXT:#8 decorator rebody -> k at {{.*}}decorator-results.cpp:[[@LINE-1]]:2
// CHECK-NEXT:  #9 set_body rebody -> k at {{.*}}decorator-results.cpp:[[@LINE-5]]:3
// CHECK-NEXT:    | {
// CHECK-NEXT:    |   return 9;
// CHECK-NEXT:    | }
// CHECK-NEXT:  #10 op:keep rebody -> k at {{.*}}decorator-results.cpp:[[@LINE-6]]:2

// A hook a result attaches runs later, with its own record.
consteval void fin(info c) { queue_injection(^^::, ^^{ int after_fin = 1; }); }
consteval decorator_result later(info) { return on_finalize(^^fin); }
@later struct T {};
// CHECK-NEXT:#11 decorator later -> T at {{.*}}decorator-results.cpp:[[@LINE-1]]:2
// CHECK-NEXT:  #12 op:on_finalize fin -> T at {{.*}}decorator-results.cpp:[[@LINE-2]]:2
// CHECK-NEXT:#13 hook:on_finalize fin -> T at {{.*}}decorator-results.cpp:[[@LINE-3]]:2
// CHECK-NEXT:  #14 queue_injection fin -> :: at {{.*}}decorator-results.cpp:[[@LINE-6]]:30
// CHECK-NEXT:    | int after_fin = 1;
// CHECK-NOT:#{{.*}}

static_assert(g() == 42 && h_extra == 5 && k() == 9);
