// RUN: %clang_cc1 -std=c++20 -fexperimental-new-constant-interpreter -ast-dump %s | FileCheck %s
// RUN: %clang_cc1 -std=c++20 -fno-experimental-new-constant-interpreter -ast-dump %s | FileCheck %s

// The value of a primitive array keeps its trailing zeros as the array
// filler, as the other evaluator gives it (clangd shows {1}, not {1, 0, ...}).

constexpr int a[10] = {1};
// CHECK:      VarDecl {{.*}} a 'const int[10]'
// CHECK-NEXT: value: Array size=10
// CHECK-NEXT: element: Int 1
// CHECK-NEXT: filler: 9 x Int 0

constexpr int z[3] = {};
// CHECK:      VarDecl {{.*}} z 'const int[3]'
// CHECK-NEXT: value: Array size=3
// CHECK-NEXT: filler: 3 x Int 0

constexpr int f[3] = {1, 2, 3};
// CHECK:      VarDecl {{.*}} f 'const int[3]'
// CHECK-NEXT: value: Array size=3
// CHECK-NEXT: elements: Int 1, Int 2, Int 3
