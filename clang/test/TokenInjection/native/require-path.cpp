// require_native_library with a path (REF-I12): an absolute path is used as
// given; a relative path (containing '/') is resolved like #include "...":
// in the directory of the current file (the header for a requirement in a
// header), then in the -fnative-macro-path= directories. A module records a
// path as the absolute path of the file found, so an importer elsewhere loads
// the same file.

// REQUIRES: system-linux
// RUN: rm -rf %t && split-file %s %t && mkdir -p %t/src/sub %t/src/inc/x %t/search/sd %t/lib %t/elsewhere %t/pcm
// RUN: %clang -shared -fPIC -nostdlib -o %t/lib/libabs.so %t/tst.c
// RUN: %clang -shared -fPIC -nostdlib -o %t/src/sub/libnext.so %t/tst.c
// RUN: %clang -shared -fPIC -nostdlib -o %t/src/inc/x/libhdr.so %t/tst.c
// RUN: %clang -shared -fPIC -nostdlib -o %t/search/sd/libsd.so %t/tst.c

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -fnative-macro-path=%t/search '-DABS="%t/lib/libabs.so"' '-DMISSING="%t/lib/libnone.so"' \
// RUN:   -verify %t/src/use.cpp

// The module interface records the path; an importer in another directory
// (and without -fnative-macro-path=) loads the same file.
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter \
// RUN:   -emit-module-interface %t/src/m.cppm -o %t/pcm/m.pcm
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -fprebuilt-module-path=%t/pcm -verify %t/elsewhere/import.cpp \
// RUN:   -dependency-file %t/import.d -MT import.o
// RUN: FileCheck --check-prefix=DEP %s < %t/import.d
// DEP: import.o:
// DEP: src/sub/libnext.so

//--- tst.c
#include <gtl/native.h>

TIN_EXPORT tin_result ok(const char *S) {
  (void)S;
  tin_result R = {1, 0};
  return R;
}

//--- src/use.cpp
#include "inc/h.h"

// Absolute: used as given.
int A = __builtin_ti_test_native_require(ABS);
// Relative: next to this file.
int B = __builtin_ti_test_native_require("sub/libnext.so");
// Relative: not next to this file, found in a search directory.
int C = __builtin_ti_test_native_require("sd/libsd.so");
// Relative: "./" is the directory of this file.
int D = __builtin_ti_test_native_require("./sub/libnext.so");

int E = __builtin_ti_test_native_require(MISSING);
// expected-error-re@-1 {{native macro library '{{.*}}lib/libnone.so' not found}}
int F = __builtin_ti_test_native_require("x/libhdr.so");
// expected-error-re@-1 {{native macro library 'x/libhdr.so' not found}}
// expected-note-re@-2 {{searched: {{.*}}src, {{.*}}search}}

//--- src/inc/h.h
// Relative to the header's directory, not the main file's.
int H = __builtin_ti_test_native_require("x/libhdr.so");

//--- src/m.cppm
export module m;
int M = __builtin_ti_test_native_require("sub/libnext.so");
export int f();

//--- elsewhere/import.cpp
// expected-no-diagnostics
import m;
int I = f();
