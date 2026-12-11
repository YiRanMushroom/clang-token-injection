// RUN: rm -rf %t && split-file %s %t && cd %t
// DEFINE: %{cc} = %clang_cc1 -std=c++26 -freflection -ftoken-injection

// recon/spec/behavior.md 4.5: the native and the target version of a module
// are distinct modules with distinct entities, so one program can contain
// both, compiled for the same target. The target version mangles as any
// module; the native version tags every name attached to it, and its
// initializer: Itanium mangles it as the module m.__native, the Microsoft ABI
// (which mangles no module) gives its names the outermost scope __native.
// Native units of m read the version from the module file and use the same names.

// RUN: %{cc} -triple x86_64-linux-gnu -emit-llvm m.cppm -o - | FileCheck m.cppm --check-prefix=IT-T
// RUN: %{cc} -triple x86_64-linux-gnu -fgcpp-native-build -emit-llvm m.cppm -o - | FileCheck m.cppm --check-prefix=IT-N
// RUN: %{cc} -triple x86_64-linux-gnu -fgcpp-native-build -emit-module-interface m.cppm -o m.n.pcm
// RUN: %{cc} -triple x86_64-linux-gnu -fgcpp-native-build -emit-llvm user.cpp -fmodule-file=m=m.n.pcm -o - | FileCheck user.cpp --check-prefix=IT
// RUN: %{cc} -triple x86_64-linux-gnu -fgcpp-native-build -emit-module-interface p.cppm -o p.n.pcm
// RUN: %{cc} -triple x86_64-linux-gnu -fgcpp-native-build -emit-llvm p.cppm -o - | FileCheck p.cppm

// RUN: %{cc} -triple x86_64-pc-windows-msvc -emit-llvm m.cppm -o - | FileCheck m.cppm --check-prefix=MS-T
// RUN: %{cc} -triple x86_64-pc-windows-msvc -fgcpp-native-build -emit-llvm m.cppm -o - | FileCheck m.cppm --check-prefix=MS-N
// RUN: %{cc} -triple x86_64-pc-windows-msvc -fgcpp-native-build -emit-module-interface m.cppm -o m.n.ms.pcm
// RUN: %{cc} -triple x86_64-pc-windows-msvc -fgcpp-native-build -emit-llvm user.cpp -fmodule-file=m=m.n.ms.pcm -o - | FileCheck user.cpp --check-prefix=MS

//--- m.cppm
export native target module m;
int seed();
extern "C" int c_fn() { return 0; }
export int h() { return 1; }
int modlink() { return 2; }
export int g = seed();
export struct S { virtual void v(); };
void S::v() {}
export template <class T> int t(T) { return 0; }
export namespace n { int f() { return 3; } }
export int use() { static int s = seed(); return s + t(1) + modlink(); }

// IT-T-DAG: @_ZW1m1g = global i32 0
// IT-T-DAG: @_ZTVW1m1S = constant
// IT-T-DAG: @_ZTIW1m1S = constant
// IT-T-DAG: @_ZZW1m3usevE1s = internal global
// IT-T-DAG: define {{.*}} @c_fn()
// IT-T-DAG: define {{.*}} @_ZW1m1hv()
// IT-T-DAG: define {{.*}} @_ZW1m7modlinkv()
// IT-T-DAG: define {{.*}} @_ZNW1m1S1vEv(
// IT-T-DAG: define linkonce_odr {{.*}} @_ZW1m1tIiEiT_(
// IT-T-DAG: define {{.*}} @_ZN1nW1m1fEv()
// IT-T-DAG: define void @_ZGIW1m()

// IT-N-DAG: @_ZW1mW8__native1g = global i32 0
// IT-N-DAG: @_ZTVW1mW8__native1S = constant
// IT-N-DAG: @_ZTIW1mW8__native1S = constant
// IT-N-DAG: @_ZZW1mW8__native3usevE1s = internal global
// IT-N-DAG: define {{.*}} @c_fn()
// IT-N-DAG: define {{.*}} @_ZW1mW8__native1hv()
// IT-N-DAG: define {{.*}} @_ZW1mW8__native7modlinkv()
// IT-N-DAG: define {{.*}} @_ZNW1mW8__native1S1vEv(
// IT-N-DAG: define linkonce_odr {{.*}} @_ZW1mW8__native1tIiEiT_(
// IT-N-DAG: define {{.*}} @_ZN1nW1mW8__native1fEv()
// IT-N-DAG: define void @_ZGIW1mW8__native()

// MS-T-DAG: @"?g@@3HA" = dso_local global i32 0
// MS-T-DAG: @"??_R0?AUS@@@8" =
// MS-T-DAG: @"?s@?1??use@@YAHXZ@4HA" = internal global
// MS-T-DAG: define {{.*}} @c_fn()
// MS-T-DAG: define {{.*}} @"?h@@YAHXZ"()
// MS-T-DAG: define {{.*}} @"?modlink@@YAHXZ"()
// MS-T-DAG: define {{.*}} @"?v@S@@UEAAXXZ"(
// MS-T-DAG: define linkonce_odr {{.*}} @"??$t@H@@YAHH@Z"(
// MS-T-DAG: define {{.*}} @"?f@n@@YAHXZ"()
// MS-T-DAG: define internal void @"??__Eg@@YAXXZ"()

// MS-N-DAG: @"?g@__native@@3HA" = dso_local global i32 0
// MS-N-DAG: @"??_R0?AUS@__native@@@8" =
// MS-N-DAG: @"?s@?1??use@__native@@YAHXZ@4HA" = internal global
// MS-N-DAG: define {{.*}} @c_fn()
// MS-N-DAG: define {{.*}} @"?h@__native@@YAHXZ"()
// MS-N-DAG: define {{.*}} @"?modlink@__native@@YAHXZ"()
// MS-N-DAG: define {{.*}} @"?v@S@__native@@UEAAXXZ"(
// MS-N-DAG: define linkonce_odr {{.*}} @"??$t@H@__native@@YAHH@Z"(
// MS-N-DAG: define {{.*}} @"?f@n@__native@@YAHXZ"()
// MS-N-DAG: define internal void @"??__Eg@__native@@YAXXZ"()

//--- user.cpp
// A native unit of m uses the names of m's native version.
native module m;
int use_all() { return h() + g + t(2) + n::f(); }

// IT-DAG: @_ZW1mW8__native1g = external global i32
// IT-DAG: declare {{.*}} @_ZW1mW8__native1hv()
// IT-DAG: declare {{.*}} @_ZN1nW1mW8__native1fEv()
// IT-DAG: declare void @_ZGIW1mW8__native()

// MS-DAG: @"?g@__native@@3HA" = external dso_local global i32
// MS-DAG: declare {{.*}} @"?h@__native@@YAHXZ"()
// MS-DAG: declare {{.*}} @"?f@n@__native@@YAHXZ"()

//--- p.cppm
// A partition of the native version: the tag follows the primary name.
export native target module m:p;
export int pf() { return 4; }
int pinit = pf();

// CHECK-DAG: define {{.*}} @_ZW1mW8__native2pfv()
// CHECK-DAG: define void @_ZGIW1mW8__nativeWP1p()
