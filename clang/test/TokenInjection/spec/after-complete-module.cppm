// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -S -emit-llvm -o - %s | FileCheck %s

// recon/spec/behavior.md 15.2: in a named module, added members carry no
// hash; they belong to the module.

module;
#include <meta>
export module m;
using namespace std::meta;
consteval void late(info c) { queue_injection(c, ^^{ int g() { return 1; } }); }
consteval decorator_result d(info) { return on_finalize(^^late); }
@d export struct F { int x; };
export int use() { F a{1}; return a.g(); }

// CHECK: define {{.*}} @_ZNW1m1F1gEv(
// CHECK-NOT: inj
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -S -emit-llvm -o - %s | FileCheck %s
