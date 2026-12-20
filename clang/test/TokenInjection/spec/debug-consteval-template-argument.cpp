// A pointer to an immediate function as a template argument (spec 6): with
// debug information, the template parameter has no value, since nothing
// refers to the function at run time.
// RUN: %clang_cc1 -triple x86_64-linux-gnu -std=c++26 -freflection -emit-llvm -debug-info-kind=limited -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-w64-mingw32 -std=c++26 -freflection -emit-llvm -debug-info-kind=limited -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++26 -freflection -emit-llvm -debug-info-kind=limited -gcodeview -o - %s | FileCheck %s

consteval int plus1(int x) { return x + 1; }
constexpr auto b = plus1;
template <auto F> int call() { return F(1); }
int use() { return call<b>(); }

// CHECK-NOT: declare {{.*}}plus1
// CHECK: !DITemplateValueParameter(name: "F", type: !{{[0-9]+}}, value: null)
// CHECK-NOT: declare {{.*}}plus1
