// Native macro libraries: a library built here is loaded by path
// (-fnative-macro-lib=) and by name (-fnative-macro-path=), its text-interface
// functions are called through the test client, extern "C" functions by their
// plain name and C++ functions by their mangled name, and the loaded file is
// a dependency (-MD).

// REQUIRES: system-linux
// RUN: rm -rf %t && split-file %s %t && mkdir %t/lib %t/empty
// RUN: %clang -shared -fPIC -nostdlib -o %t/lib/libtst.so %t/tst.c %t/mangled.cpp

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify \
// RUN:   -fnative-macro-lib=%t/lib/libtst.so %t/main.cpp
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify \
// RUN:   -fnative-macro-path=%t/empty -fnative-macro-path=%t/lib -DREQUIRE %t/main.cpp
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify \
// RUN:   -fnative-macro-lib=%t/lib/libtst.so -fnative-macro-path=%t/lib -DREQUIRE %t/main.cpp

// The file is a dependency, once, however it was loaded.
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -fnative-macro-path=%t/lib -DREQUIRE -dependency-file %t/name.d -MT main.o %t/main.cpp
// RUN: FileCheck --check-prefix=DEP %s < %t/name.d
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -fnative-macro-lib=%t/lib/libtst.so -fnative-macro-path=%t/lib -DREQUIRE \
// RUN:   -dependency-file %t/both.d -MT main.o %t/main.cpp
// RUN: FileCheck --check-prefix=DEP %s < %t/both.d
// DEP: main.o:
// DEP: main.cpp
// DEP: lib{{/|\\}}libtst.so
// DEP-NOT: libtst.so

//--- tst.c
#include <token_injection_native.h>

static char Buf[256];

TIN_EXPORT tin_result upper(const char *S) {
  int I = 0;
  for (; S[I] && I < 255; ++I)
    Buf[I] = (S[I] >= 'a' && S[I] <= 'z') ? S[I] - 'a' + 'A' : S[I];
  Buf[I] = 0;
  tin_result R = {1, Buf};
  return R;
}

TIN_EXPORT tin_result fails(const char *S) {
  (void)S;
  tin_result R = {0, "it failed"};
  return R;
}

//--- mangled.cpp
#include <token_injection_native.h>

extern "C" tin_result upper(const char *);

TIN_EXPORT tin_result mangled_upper(const char *S) { return upper(S); }

//--- main.cpp
// expected-no-diagnostics
#include <token_injection_native.h>

extern "C" tin_result upper(const char *);
extern "C" tin_result fails(const char *);
tin_result mangled_upper(const char *);

#ifdef REQUIRE
static_assert(__builtin_ti_test_native_require("tst") == 1);
static_assert(__builtin_ti_test_native_require("tst") == 1);
#endif

static_assert(__builtin_strcmp(__builtin_ti_test_native_call_text(upper, "abc"),
                               "ABC") == 0);
static_assert(__builtin_strcmp(
                  __builtin_ti_test_native_call_text(mangled_upper, "x + y"),
                  "X + Y") == 0);
static_assert(__builtin_ti_test_native_call_text(upper, "")[0] == 0);
constexpr const char *Text = __builtin_ti_test_native_call_text(upper, "q");
static_assert(Text[0] == 'Q' && Text[1] == 0);
