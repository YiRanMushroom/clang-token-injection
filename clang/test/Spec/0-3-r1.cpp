// recon/spec/behavior.md 0.3 (SPEC-FE-REVIEW-1213b): what tokens inserted at an instantiation declare
// in a namespace is attached to the module of the template, wherever the instantiation happens, as a
// friend defined in a class template is: Reg<int> and Out<long> instantiated in an importer declare
// reg and out_reg of module m.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fmodule-file=m=m.pcm \
// RUN:   -S -emit-llvm -o - user.cpp | FileCheck %s

// CHECK-DAG: define {{.*}}void @_ZW1m3regPi(
// CHECK-DAG: define {{.*}}void @_ZW1m7out_regPS_3OutIlE(
// The friend, for comparison.
// CHECK-DAG: define {{.*}}void @_ZW1m2ffPS_1FIiE(

//--- m.cppm
module;
#include <meta>
export module m;
using namespace std::meta;
export template <class T> struct Reg {
  consteval { queue_injection(^^::, ^^{ void reg(\(^^T)*) { } }); }
};
consteval decorator_result out(info c) { return define_outside(^^{ void out_reg(\(c)*) { } }); }
export template <class T> @out struct Out { };
export template <class T> struct F { friend void ff(F*) { } };

//--- user.cpp
import m;
Reg<int> r;
Out<long> o;
F<int> f;
void use() { ff(&f); }
