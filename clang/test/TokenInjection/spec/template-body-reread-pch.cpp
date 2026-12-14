// Spec 3a.2 (-fexperimental-macro-support): a kept body (a function
// template's, a generic lambda's) is in the AST, so it is read at the
// instantiation in a translation unit that imports it from a PCH as well.
//
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -include %s -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -include-pch %t.pch -emit-llvm -o - %s | FileCheck %s

#ifndef HEADER_INCLUDED
#define HEADER_INCLUDED
using seq = std::meta::token_sequence;
consteval seq int_impl(seq, seq) { return ^^{ 1 }; }
consteval seq long_impl(seq, seq) { return ^^{ 2 }; }
consteval pick!(int) = int_impl;
consteval pick!(long) = long_impl;
template <class T> int f(T t) { return pick!(t); }
inline auto l = [](auto x) { return pick!(x) * 10; };
#else
int a = f(1);
int b = f(1L);
int c = l(1L);
#endif

// CHECK-DAG: @c = {{.*}}global i32 20
// CHECK: define {{.*}} i32 @_Z1fIiEiT_(
// CHECK-NEXT: entry:
// CHECK-NEXT: %t.addr = alloca i32
// CHECK-NEXT: store i32 %t, ptr %t.addr
// CHECK-NEXT: ret i32 1
// CHECK: define {{.*}} i32 @_Z1fIlEiT_(
// CHECK-NEXT: entry:
// CHECK-NEXT: %t.addr = alloca i64
// CHECK-NEXT: store i64 %t, ptr %t.addr
// CHECK-NEXT: ret i32 2
