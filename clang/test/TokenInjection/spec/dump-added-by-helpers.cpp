// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -fdump-lang-class-final=%t.class-final %s
// RUN: FileCheck %s --input-file=%t.class-final
//
// Spec 0.3a locates what a block queues at the block, but "added by" in
// -fdump-lang-class-final names who queued each member and where: the
// queue_injection call, kept apart from the location. One block that calls
// two helpers shows both.
#include <meta>
using namespace std::meta;

consteval void first() {
  queue_injection(^^{ int a; });                // line 13
}
consteval void second() {
  queue_injection(^^{ int b; });                // line 16
}
struct S {
  consteval { first(); second(); }
  consteval { queue_injection(^^{ int c; }); }  // line 20
};
int use = sizeof(S);

// CHECK:      struct S {
// CHECK-NEXT:   int a;  // added by first at {{.*}}dump-added-by-helpers.cpp:13
// CHECK-NEXT:   int b;  // added by second at {{.*}}dump-added-by-helpers.cpp:16
// CHECK-NEXT:   int c;  // added by <consteval-block> at {{.*}}dump-added-by-helpers.cpp:20
// CHECK-NEXT: };
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -fdump-lang-class-final=%t.class-final %s
// RUN: FileCheck %s --input-file=%t.class-final
