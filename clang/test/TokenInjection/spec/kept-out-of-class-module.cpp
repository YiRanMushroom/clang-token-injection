// Spec 0.3, 3a.2 (MACRO-2): an exported class template read late (it has a
// block) whose member function or static data member is defined out of the
// class in the module: an importer's specialization reads the kept
// definition again; it belongs to the template's module, not the importer's
// global module (was: "declaration of 'f' in the global module follows
// declaration in module m"). A plain importer and a module unit; both modes.
// RUN: rm -rf %t && split-file %s %t && cd %t
// DEFINE: %{cc} = %clang_cc1 -std=c++26 -freflection -ftoken-injection -triple x86_64-linux-gnu
// RUN: %{cc} -emit-module-interface -o m.pcm m.cppm
// RUN: %{cc} -fmodule-file=m=m.pcm -emit-llvm -o - use.cpp | FileCheck %s
// RUN: %{cc} -fmodule-file=m=m.pcm -emit-llvm -o - u.cppm | FileCheck %s
// RUN: %{cc} -fexperimental-macro-support -emit-module-interface -o mp.pcm m.cppm
// RUN: %{cc} -fexperimental-macro-support -fmodule-file=m=mp.pcm -emit-llvm -o - use.cpp | FileCheck %s
// RUN: %{cc} -fexperimental-macro-support -fmodule-file=m=mp.pcm -emit-llvm -o - u.cppm | FileCheck %s
// CHECK-DAG: @_ZNW1m3BoxIiE1sE = linkonce_odr global i32 3
// CHECK-DAG: define linkonce_odr {{.*}}i32 @_ZNW1m3BoxIiE1fEi(

//--- m.cppm
export module m;
export template <class T> struct Box { consteval { } int f(int x); static int s; };
template <class T> int Box<T>::f(int x) { return x + 1; }
template <class T> int Box<T>::s = 3;

//--- use.cpp
import m;
int main() { return Box<int>{}.f(2) + Box<int>::s; }

//--- u.cppm
export module u;
import m;
export int g() { return Box<int>{}.f(2) + Box<int>::s; }
