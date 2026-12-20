// A static data member added to a complete class is defined where it is
// added: an inline one is emitted when it is used, as one written in the class
// is. Also in a nested class added with it, and in a class of a named module
// that an importer adds to.
// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -S -emit-llvm plain.cpp -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++26 -freflection -ftoken-injection -emit-llvm plain.cpp -o - | FileCheck %s --check-prefix=MSVC
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile widget.cppm -o widget.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -S -emit-llvm -fmodule-file=widget=widget.pcm user.cpp -o - | FileCheck %s --check-prefix=MOD

//--- plain.cpp
#include <meta>
struct Widget { int x = 1; };
consteval {
  std::meta::queue_injection(^^Widget, ^^{
    static inline int tag = 100;
    struct Nested { static inline int count = 3; };
  });
}
int use() { return Widget::tag + Widget::Nested::count; }
// CHECK-DAG: @_ZN6Widget3tagB19inj{{[0-9a-f]+}}E = linkonce_odr {{.*}} 100
// CHECK-DAG: @_ZN6Widget6NestedB19inj{{[0-9a-f]+}}5countE = linkonce_odr {{.*}} 3
// MSVC-DAG: @"?tag@[abi:inj{{[0-9a-f]+}}]@Widget@@2HA" = linkonce_odr {{.*}} 100
// MSVC-DAG: @"?count@Nested@[abi:inj{{[0-9a-f]+}}]@Widget@@2HA" = linkonce_odr {{.*}} 3

//--- widget.cppm
export module widget;
export struct Widget { int x = 1; };

//--- user.cpp
#include <meta>
import widget;
consteval {
  std::meta::queue_injection(^^Widget, ^^{ static inline int tag = 100; });
}
int use() { return Widget::tag; }
// MOD: @_ZNW6widget6Widget3tagB19inj{{[0-9a-f]+}}E = linkonce_odr {{.*}} 100
