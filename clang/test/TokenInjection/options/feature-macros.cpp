// Feature-test macros and option implications of the token injection options.

// RUN: %clang_cc1 -std=c++26 -E -dM %s -o - | FileCheck --check-prefix=NONE %s
// NONE-NOT: __cpp_impl_token_injection
// NONE-NOT: __CLANG_CXX_REFLECTION__

// -ftoken-injection implies -freflection.
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -E -dM %s -o - | FileCheck --check-prefixes=TI,NODEC,NOTR %s
// TI-DAG: #define __CLANG_CXX_REFLECTION__ 1
// TI-DAG: #define __cpp_impl_token_injection 202410L
// NODEC-NOT: __cpp_impl_metaclass
// NOTR-NOT: __cpp_impl_token_reflections

// Every other option implies -ftoken-injection.
// RUN: %clang_cc1 -std=c++26 -fproc-macro -E -dM %s -o - | FileCheck --check-prefix=TI %s
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -E -dM %s -o - | FileCheck --check-prefix=TI %s
// RUN: %clang_cc1 -std=c++26 -ftoken-reflections -E -dM %s -o - | FileCheck --check-prefixes=TI,TR %s
// TR-DAG: #define __cpp_impl_token_reflections 202611L
// RUN: %clang_cc1 -std=c++26 -fdecorators -E -dM %s -o - | FileCheck --check-prefixes=TI,DEC %s
// RUN: %clang_cc1 -std=c++26 -fmetaclass -E -dM %s -o - | FileCheck --check-prefixes=TI,DEC %s
// DEC-DAG: #define __cpp_impl_metaclass 202612L

// -fsplice-ctor-dtor implies -freflection only.
// RUN: %clang_cc1 -std=c++26 -fsplice-ctor-dtor -E -dM %s -o - | FileCheck --check-prefix=SPLICE %s
// SPLICE: #define __CLANG_CXX_REFLECTION__ 1
// SPLICE-NOT: __cpp_impl_token_injection
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -E -dM %s -o - | FileCheck --check-prefix=NONE %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support -E -dM %s -o - | FileCheck --check-prefixes=TI,NODEC,NOTR %s
// RUN: %clang_cc1 -std=c++26 -fproc-macro -E -dM %s -o - | FileCheck --check-prefix=TI %s
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -E -dM %s -o - | FileCheck --check-prefix=TI %s
// RUN: %clang_cc1 -std=c++26 -ftoken-reflections -E -dM %s -o - | FileCheck --check-prefixes=TI,TR %s
// RUN: %clang_cc1 -std=c++26 -fdecorators -E -dM %s -o - | FileCheck --check-prefixes=TI,DEC %s
// RUN: %clang_cc1 -std=c++26 -fmetaclass -E -dM %s -o - | FileCheck --check-prefixes=TI,DEC %s
// RUN: %clang_cc1 -std=c++26 -fsplice-ctor-dtor -E -dM %s -o - | FileCheck --check-prefix=SPLICE %s
