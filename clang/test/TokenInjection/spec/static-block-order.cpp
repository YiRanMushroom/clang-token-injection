// recon/spec/behavior.md 16d, at namespace scope: a block runs in its
// translation unit in the order written, together with the variables
// (int a = f(); static { use(a); } sees a initialized): also after a
// variable of internal linkage whose initializer has no side effects (one
// the compiler emits only when it is used), in a nested namespace, after a
// block, and in a module unit, at -O0 and -O2.

// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection \
// RUN:   --precompile m.cppm -o m.pcm
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection \
// RUN:   -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fmodule-file=m=m.pcm main.cpp m.o -o prog
// RUN: ./prog | FileCheck %s --check-prefix=MAIN
// RUN: ./prog | FileCheck %s --check-prefix=MOD
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection \
// RUN:   -O2 -fmodule-file=m=m.pcm main.cpp m.o -o prog2
// RUN: ./prog2 | FileCheck %s --check-prefix=MAIN

// MAIN:      t init 1
// MAIN-NEXT: t block a=1
// MAIN-NEXT: t block b=2 c=3
// MAIN-NEXT: t init 4
// MAIN-NEXT: t block d=4 seen=1
// MAIN-NEXT: t init 5
// MAIN-NEXT: t block e=5
// MAIN-NEXT: t main

// MOD:      m init 1
// MOD-NEXT: m block a=1
// MOD-NEXT: m init 2
// MOD-NEXT: m block b=2

//--- m.cppm
module;
#include <cstdio>
export module m;
int f(int x) { std::printf("m init %d\n", x); return x; }
export int a = f(1);
static { std::printf("m block a=%d\n", a); }
int b = f(2);
static { std::printf("m block b=%d\n", b); }
export void touch() {}

//--- main.cpp
#include <cstdio>
import m;
static int f(int x) { std::printf("t init %d\n", x); return x; }
static int seen = 0;
int a1 = f(1);
static { std::printf("t block a=%d\n", a1); }
static int b = a1 + 1;
namespace { int c = a1 + 2; }
static { std::printf("t block b=%d c=%d\n", b, c); ++seen; }
int d = f(4);
static { std::printf("t block d=%d seen=%d\n", d, seen); }
namespace n {
int e = f(5);
static { std::printf("t block e=%d\n", e); }
}
int main() {
  touch();
  std::printf("t main\n");
}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   --precompile m.cppm -o m.pcm
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   -fmodule-file=m=m.pcm main.cpp m.o -o prog
// RUN: ./prog | FileCheck %s --check-prefix=MAIN
// RUN: ./prog | FileCheck %s --check-prefix=MOD
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   -O2 -fmodule-file=m=m.pcm main.cpp m.o -o prog2
// RUN: ./prog2 | FileCheck %s --check-prefix=MAIN
