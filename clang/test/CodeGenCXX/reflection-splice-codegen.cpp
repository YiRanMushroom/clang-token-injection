// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
//
// SPLICE-WRAP-1: a non-dependent object splice in a template body keeps its
// constant through instantiation (was: TreeTransform dropped the
// ConstantExpr and CodeGen asserted on a non-unique OpaqueValueExpr).

using info = decltype(^^int);
consteval info robj(const int &x) { return __builtin_meta_reflect_object(x); }
const int g = 7;
template <class T> T f() { return [:robj(g):] + T(1); }
template <class T> const T *p() { return &[:robj(g):]; }
int a = f<int>();
const int *b = p<int>();

// CHECK-LABEL: define {{.*}} @_Z1fIiET_v(
// CHECK:         load i32, ptr @_ZL1g
// CHECK-NEXT:    add nsw i32 %{{.*}}, 1
// CHECK-LABEL: define {{.*}} @_Z1pIiEPKT_v(
// CHECK:         ret ptr @_ZL1g
