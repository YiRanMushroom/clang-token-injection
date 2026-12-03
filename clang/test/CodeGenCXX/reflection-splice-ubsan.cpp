// RUN: %clang_cc1 -std=c++26 -freflection -triple x86_64-linux-gnu -emit-llvm -o - %s -fsanitize=null -fexperimental-new-constant-interpreter | FileCheck %s
//
// A reference cannot be null: a member access or member call through a splice
// of a reference needs no null check, as through its name.

struct A {
  int foo;
  int load_member() { return foo; }

  // CHECK-LABEL: define {{.*}} @_ZN1A22call_through_referenceERS_
  static int call_through_reference(A &a) {
    // CHECK-NOT: call void @__ubsan_handle_type_mismatch
    return [:^^a:].load_member();
    // CHECK: ret i32
  }

  // CHECK-LABEL: define {{.*}} @_ZN1A22read_through_referenceERS_
  static int read_through_reference(A &a) {
    // CHECK-NOT: call void @__ubsan_handle_type_mismatch
    return [:^^a:].foo;
    // CHECK: ret i32
  }
};

int use(A &a) {
  return A::call_through_reference(a) + A::read_through_reference(a);
}
