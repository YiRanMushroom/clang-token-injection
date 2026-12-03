// A module interface that requires a native macro library records the name in
// its module file; every importer loads the library when the module file is
// read, for direct and indirect imports alike, searching the
// -fnative-macro-path= directories, then the module file's directory. The
// interface's own requirement searches only -fnative-macro-path=. The loaded
// file is a dependency of the importer (-MD).

// REQUIRES: system-linux
// RUN: rm -rf %t && split-file %s %t && mkdir %t/lib %t/pcm %t/empty
// RUN: %clang -shared -fPIC -nostdlib -o %t/lib/libtst.so %t/tst.c

// The interface finds the library in -fnative-macro-path= only.
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter \
// RUN:   -fnative-macro-path=%t/lib -emit-module-interface %t/m.cppm -o %t/pcm/m.pcm
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter \
// RUN:   -fnative-macro-path=%t/lib -fprebuilt-module-path=%t/pcm \
// RUN:   -emit-module-interface %t/a.cppm -o %t/pcm/a.pcm

// Direct import: found in -fnative-macro-path=.
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify \
// RUN:   -fnative-macro-path=%t/empty -fnative-macro-path=%t/lib -fprebuilt-module-path=%t/pcm %t/use.cpp
// Indirect import (a imports m and does not require the library itself).
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify \
// RUN:   -fnative-macro-path=%t/lib -fprebuilt-module-path=%t/pcm %t/use-indirect.cpp

// The importer's dependency output lists the library, once.
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -fnative-macro-path=%t/lib -fprebuilt-module-path=%t/pcm \
// RUN:   -dependency-file %t/use.d -MT use.o %t/use-indirect.cpp
// RUN: FileCheck --check-prefix=DEP %s < %t/use.d
// DEP: use.o:
// DEP: use-indirect.cpp
// DEP: lib{{/|\\}}libtst.so
// DEP-NOT: libtst.so

// Found in the module file's directory, without -fnative-macro-path= (the
// language options of the module, which -fnative-macro-path= implied, must
// still match: -fnative-call).
// RUN: mv %t/lib/libtst.so %t/pcm/
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify \
// RUN:   -fnative-call -fprebuilt-module-path=%t/pcm %t/use.cpp
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify \
// RUN:   -fnative-call -fprebuilt-module-path=%t/pcm %t/use-indirect.cpp

//--- tst.c
#include <token_injection_native.h>

static char Buf[256];

static tin_result map(const char *S, int Upper) {
  int I = 0;
  for (; S[I] && I < 255; ++I) {
    char C = S[I];
    if (Upper && C >= 'a' && C <= 'z')
      C = C - 'a' + 'A';
    if (!Upper && C >= 'A' && C <= 'Z')
      C = C - 'A' + 'a';
    Buf[I] = C;
  }
  Buf[I] = 0;
  tin_result R = {1, Buf};
  return R;
}

TIN_EXPORT tin_result upper(const char *S) { return map(S, 1); }
TIN_EXPORT tin_result lower(const char *S) { return map(S, 0); }

//--- m.cppm
module;
#include <token_injection_native.h>
export module m;
static_assert(__builtin_ti_test_native_require("tst") == 1);
static_assert(__builtin_ti_test_native_require("tst") == 1);
export extern "C" tin_result upper(const char *);

//--- a.cppm
module;
#include <token_injection_native.h>
export module a;
import m;
export extern "C" tin_result lower(const char *);

//--- use.cpp
// expected-no-diagnostics
import m;
static_assert(__builtin_strcmp(__builtin_ti_test_native_call_text(upper, "abc"),
                               "ABC") == 0);

//--- use-indirect.cpp
// expected-no-diagnostics
import a;
static_assert(__builtin_strcmp(__builtin_ti_test_native_call_text(lower, "XyZ"),
                               "xyz") == 0);
