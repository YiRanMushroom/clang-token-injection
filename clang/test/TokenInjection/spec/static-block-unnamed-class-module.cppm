// Spec 16d: a static block in an unnamed class of a module unit runs as one
// outside a module does, a typedef-named class included: the module unit
// runs it, and the importer does not run it again.
// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Werror --precompile m.cppm -o m.pcm
// RUN: %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fmodule-file=m=m.pcm -c use.cpp -o use.o
// RUN: %clangxx %{cxx-stdlib-run} m.o use.o -o run
// RUN: ./run | sort | FileCheck %s

//--- m.cppm
module;
#include <cstdio>
export module m;
export typedef struct { static { std::puts("typedef"); } } named;
export struct outer { struct { static { std::puts("member"); } } m; };
struct { static { std::puts("unnamed"); } } g;

//--- use.cpp
import m;
int main() { named n; outer o; (void)n; (void)o; }

// CHECK:      member
// CHECK-NEXT: typedef
// CHECK-NEXT: unnamed
// CHECK-NOT:  {{.}}
