// What an importer adds to a class of a named module belongs to the importer:
// it carries the content tag and its definitions are inline, so equal content
// from two importers merges and different content does not clash. What the
// module itself adds, and what a template's own block adds to a specialization
// while it is defined in an importer, belongs to the module: no tag.
// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile widget.cppm -o widget.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -S -emit-llvm widget.pcm -o widget.ll
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -S -emit-llvm -fmodule-file=widget=widget.pcm a.cpp -o a.ll
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -S -emit-llvm -fmodule-file=widget=widget.pcm b.cpp -o b.ll
// RUN: FileCheck %s --check-prefix=MOD < widget.ll
// RUN: cat a.ll b.ll | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++26 -freflection -ftoken-injection -emit-module-interface widget.cppm -o widget-ms.pcm
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++26 -freflection -ftoken-injection -emit-llvm -fmodule-file=widget=widget-ms.pcm a.cpp -o - | FileCheck %s --check-prefix=MSVC

//--- widget.cppm
module;
#include <meta>
export module widget;
export struct Widget { int x = 1; };

// Added by the module itself: the module's member.
export struct Own { int x = 2; };
consteval { std::meta::queue_injection(^^Own, ^^{ int own() const { return x; } }); }
// MOD: define {{.*}} @_ZNKW6widget3Own3ownEv(

// A block of the template adds a member to each specialization.
export template <class T> struct Box {
  T v{};
  consteval { std::meta::queue_injection(^^{ T get() const { return v; } }); }
};

//--- a.cpp
#include <meta>
import widget;
consteval {
  std::meta::queue_injection(^^Widget, ^^{
    int extra() const { return x + 10; }
    struct Nested { int f() const { return 3; } };
  });
  std::meta::queue_injection(^^Widget, ^^{ int diff() const { return 1; } });
}
int use_a() {
  Widget w;
  Widget::Nested n;
  return w.extra() + n.f() + w.diff() + Box<int>{}.get() + Own{}.own();
}
// The equal content of both importers: one name, linkonce_odr.
// CHECK-DAG: define linkonce_odr {{.*}} @_ZNKW6widget6Widget5extraB19inj[[EXTRA:[0-9a-f]+]]Ev(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZNKW6widget6Widget6NestedB19inj[[NESTED:[0-9a-f]+]]1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZNKW6widget6Widget4diffB19inj[[DIFF:[0-9a-f]+]]Ev(
// The template's own block, at an instantiation in the importer: no tag.
// CHECK-DAG: define linkonce_odr {{.*}} @_ZNKW6widget3BoxIiE3getEv(
// CHECK: ; ModuleID = 'b.cpp'
// CHECK-NOT: @_ZNKW6widget6Widget4diffB19inj[[DIFF]]Ev
// CHECK-DAG: define linkonce_odr {{.*}} @_ZNKW6widget6Widget5extraB19inj[[EXTRA]]Ev(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZNKW6widget6Widget6NestedB19inj[[NESTED]]1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZNKW6widget3BoxIiE3getEv(
// MSVC-DAG: define linkonce_odr {{.*}} @"?extra@[abi:inj{{[0-9a-f]+}}]@Widget@@QEBAHXZ"
// MSVC-DAG: define linkonce_odr {{.*}} @"?diff@[abi:inj{{[0-9a-f]+}}]@Widget@@QEBAHXZ"
// MSVC-DAG: define linkonce_odr {{.*}} @"?get@?$Box@H@@QEBAHXZ"

//--- b.cpp
#include <meta>
import widget;
consteval {
  std::meta::queue_injection(^^Widget, ^^{
    int extra() const { return x + 10; }
    struct Nested { int f() const { return 3; } };
  });
  std::meta::queue_injection(^^Widget, ^^{ int diff() const { return 2; } });
}
int use_b() {
  Widget w;
  Widget::Nested n;
  return w.extra() + n.f() + w.diff() + Box<int>{}.get();
}
