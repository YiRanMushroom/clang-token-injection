// Spec 16d: a static block in an unnamed class runs like any other; where the
// class has no name for linkage, it runs once in each translation unit that
// defines the class. Two translation units include the same header.
// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Wall -Wextra -Werror -c a.cpp -o a.o
// RUN: %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Wall -Wextra -Werror -c b.cpp -o b.o
// RUN: %clangxx %{cxx-stdlib-run} a.o b.o -o run
// RUN: ./run | sort | FileCheck %s

//--- h.h
#include <cstdio>
// A typedef gives the class a name for linkage: once in the program.
typedef struct { static { std::puts("typedef"); } } named;
// An unnamed member class, a class nested in one, an anonymous union: once.
struct outer { struct { static { std::puts("member"); } } m; };
struct outer2 { struct { struct in { static { std::puts("nested"); } }; } m; };
struct u { union { int a; static { std::puts("anonymous union"); } }; };
// No name for linkage: once in each translation unit. The block is in the
// class's scope.
static struct {
  static int f() { return 3; }
  static { std::printf("unnamed %d\n", f()); }
} g;

//--- a.cpp
#include "h.h"
int main() {}

//--- b.cpp
#include "h.h"

// CHECK:      anonymous union
// CHECK-NEXT: member
// CHECK-NEXT: nested
// CHECK-NEXT: typedef
// CHECK-NEXT: unnamed 3
// CHECK-NEXT: unnamed 3
// CHECK-NOT:  {{.}}
