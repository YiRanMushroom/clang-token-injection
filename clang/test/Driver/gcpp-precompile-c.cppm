// CMake before 4.5 compiles a module it needs only for its BMI with
// --precompile and also -c (gcpp imported modules): -c says nothing more and
// is not reported as unused. -Xclang= passes one option (gcppConfig.cmake
// uses it for -fdepfile-entry=, which CMake cannot merge away).
// RUN: %clang -### --precompile -c -std=c++20 %s -o %t.pcm 2>&1 | FileCheck %s
// RUN: %clang -### --precompile-reduced-bmi -c -std=c++20 %s -o %t.pcm 2>&1 | FileCheck %s
// RUN: %clang -### -c -std=c++20 -Xclang=-fdepfile-entry=a -Xclang=-fdepfile-entry=b %s -o %t.o 2>&1 | FileCheck %s --check-prefix=XCLANG
// CHECK-NOT: argument unused
// CHECK: "-emit-{{(reduced-)?}}module-interface"
// XCLANG: "-fdepfile-entry=a" "-fdepfile-entry=b"
export module m;
