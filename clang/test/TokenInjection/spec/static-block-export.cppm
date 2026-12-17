// Spec 16d (P3294 e5552bd, SPEC-STATIC-BLOCK-EXPORT): a block declares no
// name, so 'export static { }' is ill-formed; inside 'export { }' a block is
// allowed and runs as it would outside. Neither names the block's variable.
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -triple x86_64-linux-gnu -emit-module-interface -verify -o %t.pcm %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -triple x86_64-linux-gnu -emit-module-interface -DOK -o %t2.pcm %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -triple x86_64-linux-gnu -emit-llvm -o - %t2.pcm | FileCheck %s
export module sbx;
int runs = 0;
#ifndef OK
export static { ++runs; } // expected-error {{a static block cannot be exported}}
#endif
export { static { ++runs; } }
export {
  int f();
  static { ++runs; }
}
// Both blocks run.
// CHECK-DAG: store i8 1, ptr @_ZL16__static_block.0
// CHECK-DAG: store i8 1, ptr @_ZL16__static_block.1
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -emit-module-interface -verify -o %t.pcm %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -emit-module-interface -DOK -o %t2.pcm %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -emit-llvm -o - %t2.pcm | FileCheck %s
