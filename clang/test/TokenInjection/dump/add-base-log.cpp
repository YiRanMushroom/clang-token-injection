// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -fdump-lang-injection=stdout %s | FileCheck %s --match-full-lines --strict-whitespace

// The expansion log records add_base (T4-ADD) as the GCC implementation
// does: the class, the function that called it, and below the record the
// access, virtual, the base and its initializer.

#include <meta>

using namespace std::meta;

// CHECK:;; -fdump-lang-injection, format 1

namespace ns {
struct Base {};
} // namespace ns
struct Counter {
  Counter(int) {}
};
struct V {};

consteval void add_counter(info c) { add_base(c, ^^Counter, ^^{ (1 + 2) }); }

struct S {
  consteval {
    add_base(^^S, ^^ns::Base);
    add_counter(^^S);
    add_base(^^S, define_base(^^V, {.access = access_kind::protected_,
                                    .is_virtual = true}));
  }
  S() {}
};
// CHECK-NEXT:#1 add_base <consteval-block> -> S at {{.*}}add-base-log.cpp:25:5
// CHECK-NEXT:  | public ns::Base
// CHECK-NEXT:#2 add_base add_counter -> S at {{.*}}add-base-log.cpp:21:38
// CHECK-NEXT:  | public Counter initialized with (1 + 2)
// CHECK-NEXT:#3 add_base <consteval-block> -> S at {{.*}}add-base-log.cpp:27:5
// CHECK-NEXT:  | protected virtual V
