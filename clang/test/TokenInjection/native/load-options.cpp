// -fnative-macro-path=<dir>: repeatable, passed on by the driver in order,
// implies -fnative-call (and so -ftoken-injection), needs C++26.

// RUN: %clang -### -std=c++26 -fnative-macro-path=a -fnative-macro-path=b/c -fsyntax-only %s 2>&1 \
// RUN:   | FileCheck --check-prefix=DRIVER %s
// DRIVER: "-cc1"
// DRIVER-SAME: "-fnative-macro-path=a" "-fnative-macro-path=b/c"

// RUN: %clang_cc1 -std=c++26 -fexperimental-new-constant-interpreter -fnative-macro-path=a -fsyntax-only -verify %s
// RUN: not %clang_cc1 -std=c++23 -fexperimental-new-constant-interpreter -fnative-macro-path=a -fsyntax-only %s 2>&1 \
// RUN:   | FileCheck --check-prefix=CXX23 %s
// CXX23: error: '-fnative-macro-path=a' requires '-std=c++26' or later

// expected-no-diagnostics
static_assert(__cpp_impl_token_injection == 202410L);
