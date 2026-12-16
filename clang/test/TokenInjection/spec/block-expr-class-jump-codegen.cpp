// recon/spec/behavior.md 16a: a valued if or switch of class type with a
// branch that is a jump (throw, return, break, continue): the class value is
// emitted into the result, the jump branch leaves and gets no value.

// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fcxx-exceptions -fexceptions \
// RUN:   -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support \
// RUN:   -fcxx-exceptions -fexceptions -triple x86_64-linux-gnu -emit-llvm -o - %s \
// RUN:   | FileCheck %s

struct S { int a; };
struct Big { int v[8]; };

// CHECK-LABEL: define {{.*}} i32 @_Z1ki(
// CHECK: call void @__cxa_throw(
// CHECK-NEXT: unreachable
S k(int c) { return ({ if (c > 0) { S{1} } else { throw 1 } }); }

// CHECK-LABEL: define {{.*}} void @_Z1mi(
// CHECK: store i32 7
S *sink;
Big m(int c) {
  Big b = ({ if (c > 0) { Big{{7}} } else { return Big{{9}}; } });
  return b;
}

// CHECK-LABEL: define {{.*}} i32 @_Z4loopi(
int loop(int n) {
  int sum = 0;
  for (int i = 0; i != n; ++i) {
    S s = ({ if (i == 3) { continue } else if (i == 5) { break } else { S{i} } });
    sum += s.a;
  }
  return sum;
}

// CHECK-LABEL: define {{.*}} i32 @_Z2swi(
S sw(int c) {
  return ({ switch (c) { case 0: S{4} case 1: throw 2 default: S{5} } });
}
