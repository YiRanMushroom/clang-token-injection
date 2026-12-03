// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:   -triple x86_64-unknown-linux-gnu -emit-llvm -debug-info-kind=limited -o - %s | FileCheck %s

// P4101 consteval-only values in CodeGen and debug info (as the GCC fork):
// std::meta::info is described as an unspecified type "decltype(^^int)"; a
// template argument with a consteval-only value has no value in the debug
// info; an immediate variable (its value has a consteval-only constituent) is
// not emitted; a null reflection reaches run time as zero.

using info = decltype(^^int);

// A using-declaration of a consteval function taking info.
consteval bool f(info) { return true; }
namespace M { using ::f; }

// Template arguments of type info.
template <info R> struct T {};
template <info R> int v = 1;

// A using-declaration of an immediate variable.
namespace N {
constexpr info k = ^^int;
consteval info g() { return ^^int; }
}
using N::k;

// A null reflection at run time.
info null_global;
struct S { info r; int i; };
S s_global{};

int main() {
  T<^^int> t;
  (void)t;
  constexpr auto r = N::g(); // immediate variable: not emitted
  return v<^^int>;
}

// CHECK: @null_global = global i64 0
// CHECK: @s_global = global %struct.S zeroinitializer
// CHECK: @_Z1vILDmtyiEE = linkonce_odr global i32 1

// CHECK-LABEL: define {{.*}} @main(
// CHECK-NOT: %r = alloca
// CHECK: ret i32

// CHECK-DAG: !DIBasicType(tag: DW_TAG_unspecified_type, name: "decltype(^^int)")
// CHECK-DAG: !DITemplateValueParameter(name: "R", type: !{{[0-9]+}}, value: null)
// CHECK-NOT: !DILocalVariable(name: "r"
