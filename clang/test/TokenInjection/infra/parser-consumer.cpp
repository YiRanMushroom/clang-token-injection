// Declarations injected into a namespace reach the ASTConsumer: with the
// top-level declaration that contains them if the parser has not finished it,
// one by one otherwise.

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// The translation unit.
static_assert(__builtin_ti_test_parse_decls("int at_tu() { return 1; }"));
// CHECK-DAG: define {{.*}}i32 @_Z5at_tuv()

// A namespace being parsed.
namespace open {
static_assert(__builtin_ti_test_parse_decls("int in_open() { return 2; }"));
namespace inner {
static_assert(__builtin_ti_test_parse_decls("int in_inner() { return 3; }"));
}
}
// CHECK-DAG: define {{.*}}i32 @_ZN4open7in_openEv()
// CHECK-DAG: define {{.*}}i32 @_ZN4open5inner8in_innerEv()

// A namespace the parser has finished: from the out-of-line definition of a
// member function.
namespace closed {
void f();
}
void closed::f() {
  (void)__builtin_ti_test_parse_decls(
      "int late() { return 4; } int late_var = 5;");
}
// CHECK-DAG: define {{.*}}i32 @_ZN6closed4lateEv()
// CHECK-DAG: @_ZN6closed8late_varE = global i32 5

// A finished namespace inside a linkage specification being parsed.
extern "C++" {
namespace in_spec {
void g();
}
void in_spec::g() {
  (void)__builtin_ti_test_parse_decls("int in_linkage() { return 6; }");
}
}
// CHECK-DAG: define {{.*}}i32 @_ZN7in_spec10in_linkageEv()
