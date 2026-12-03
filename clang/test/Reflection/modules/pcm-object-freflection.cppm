// A module BMI compiled to an object with the flags it was built with
// (build systems pass -std=c++26 -freflection to both steps): the language of
// a .pcm input comes from the file, so -freflection is not checked against the
// command line there (it used to fail: "only supported in C++26 mode").
// RUN: rm -rf %t && mkdir %t
// RUN: %clang -std=c++26 -freflection -fexperimental-new-constant-interpreter --precompile %s -o %t/m.pcm
// RUN: %clang -std=c++26 -freflection -fexperimental-new-constant-interpreter -c %t/m.pcm -o %t/m.o
// RUN: %clang -freflection -c %t/m.pcm -o %t/m2.o
// RUN: not %clang -std=c++23 -freflection -fsyntax-only -x c++ %s 2>&1 | FileCheck %s
// CHECK: error: option {{.*}}-freflection{{.*}} is only supported when compiling in C++26 mode

export module m;
consteval int g() { return sizeof(typename [:^^int:]); }
export int f() { return g(); }
