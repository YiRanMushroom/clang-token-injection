// RUN: %clang_cc1 -triple x86_64-linux-gnu -std=c++26 -fexperimental-new-constant-interpreter -Wno-unused-value -emit-llvm -o - %s | FileCheck %s

// A constant variable named as a discarded-value expression in a lambda is not
// odr-used and so not captured ([basic.def.odr]p5); its address is formed from
// a constant copy instead of the enclosing function's variable.

struct S { int m; };

void g() {
  constexpr int r = 1;
  constexpr S s{1};
  [] { r; (void)r; s.m; (0, r); }();
}

// CHECK: %class.anon = type { i8 }
// CHECK-LABEL: define internal void @"_ZZ1gvENK3$_0clEv"
// CHECK-NOT: load i32
// CHECK: ret void
