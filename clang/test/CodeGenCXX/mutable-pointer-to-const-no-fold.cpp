// RUN: %clang_cc1 -triple x86_64-linux-gnu -std=c++20 -fexperimental-new-constant-interpreter -emit-llvm -o - %s | FileCheck %s

// A mutable pointer whose pointee is const is not a constant: a read of it
// must not be folded to its initializer, even at -O0. Only a pointer that is
// itself const (or constexpr) may be folded.

const int *r = nullptr;
static const int *sr = nullptr;
thread_local const int *t = nullptr;
const int *const kc = nullptr;
constexpr const int *ce = nullptr;

void set(const int *p) { r = p; sr = p; t = p; }

// CHECK-LABEL: define {{.*}}i32 @_Z6globalv()
// CHECK: load ptr, ptr @r
// CHECK: icmp
int global() { if (!r) return 1; return 2; }

// CHECK-LABEL: define {{.*}}i32 @_Z8globalEqv()
// CHECK: load ptr, ptr @r
int globalEq() { return r == nullptr ? 1 : 2; }

// CHECK-LABEL: define {{.*}}i32 @_Z12staticGlobalv()
// CHECK: load ptr, ptr @_ZL2sr
// CHECK: icmp
int staticGlobal() { if (!sr) return 1; return 2; }

// CHECK-LABEL: define {{.*}}i32 @_Z3tlsv()
// CHECK: call {{.*}}ptr @llvm.threadlocal.address.p0(ptr {{.*}}@t)
// CHECK: load ptr, ptr
// CHECK: icmp
int tls() { if (!t) return 1; return 2; }

// CHECK-LABEL: define {{.*}}i32 @_Z11constGlobalv()
// CHECK-NOT: load
// CHECK: ret i32 1
int constGlobal() { if (!kc) return 1; return 2; }

// CHECK-LABEL: define {{.*}}i32 @_Z15constexprGlobalv()
// CHECK-NOT: load
// CHECK: ret i32 1
int constexprGlobal() { if (!ce) return 1; return 2; }
