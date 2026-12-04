// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:   -triple i686-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s

// A null std::meta::info reaches run time as an integer as wide as a pointer
// (sizeof(info) == sizeof(void*)), zero, as in the GCC fork.

using info = decltype(^^int);

info g;
struct S { info r; int i; };
S s{};

info id(info x) { return x; }
bool is_null() { info l{}; l = id(l); return l == info{}; }

// CHECK: %struct.S = type { i32, i32 }
// CHECK: @g = global i32 0, align 4
// CHECK: @s = global %struct.S zeroinitializer, align 4
// CHECK: define {{.*}} i32 @_Z2idDm(i32 noundef %x)
// CHECK-LABEL: define {{.*}} @_Z7is_nullv(
// CHECK: store i32 0, ptr %l
// CHECK: icmp eq i32 %{{.*}}, 0
