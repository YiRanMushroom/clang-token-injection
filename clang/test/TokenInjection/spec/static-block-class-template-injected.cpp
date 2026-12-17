// Spec 16d (MISC-2): a static { } block that reaches a class template's
// specialization through injected tokens (a consteval block) or an
// after-head decorator: each specialization has its own block, which runs.
// Its function, used by the variable that runs it before the member bodies
// are read, is read at once (it was kept to be read when used, never read:
// "undefined symbol C<int>::__static_block.0()"). Both modes.
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators %s -o %t && %t | FileCheck %s
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support %s -o %t2 && %t2 | FileCheck %s
#include <cstdio>
#include <meta>
using namespace std::meta;
template <class T> struct C {
  consteval { queue_injection(^^{ static { std::printf("C block %d\n", (int)sizeof(T)); } }); }
};
C<int> ci;
C<long> cl;
consteval decorator_result reg(info) { return add_members(^^{ static { std::puts("reg block"); } }); }
template <class T> @reg struct D { };
D<int> di;
int main() { std::puts("main"); }
// CHECK-DAG: C block 4
// CHECK-DAG: C block 8
// CHECK-DAG: reg block
// CHECK: main
