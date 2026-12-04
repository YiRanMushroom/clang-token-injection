// Native macro libraries: a library that is not found (with and without
// search directories), names that are not library names, files that cannot be
// loaded (by path and by name), symbols that are not defined, a native
// function that fails. Each library name and each file is tried once; a
// function is still looked up after a library failed to load (as GCC).

// REQUIRES: system-linux
// RUN: rm -rf %t && split-file %s %t && mkdir %t/lib %t/empty
// RUN: %clang -shared -fPIC -nostdlib -o %t/lib/libtst.so %t/tst.c
// RUN: echo "not a shared library" > %t/lib/libbad.so

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -verify=nodirs %t/require.cpp
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -fnative-macro-path=%t/empty -fnative-macro-path=%t/lib -verify=dirs -DDIRS %t/require.cpp

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -verify=nolib %t/call.cpp
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -fnative-macro-lib=%t/lib/libtst.so -verify=cmdline %t/call.cpp
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -fnative-macro-path=%t/lib -DREQUIRE -verify=required %t/call.cpp
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -fnative-macro-lib=%t/lib/libbad.so -verify=badlib %t/call.cpp

//--- tst.c
#include <gtl/native.h>

TIN_EXPORT tin_result fails(const char *S) {
  (void)S;
  tin_result R = {0, "it failed"};
  return R;
}

TIN_EXPORT tin_result fails_silently(const char *S) {
  (void)S;
  tin_result R = {0, 0};
  return R;
}

//--- require.cpp
int A = __builtin_ti_test_native_require("nosuch");
// nodirs-error@-1 {{native macro library 'nosuch' ('libnosuch.so') not found}}
// nodirs-note@-2 {{no directory was searched; use '-fnative-macro-path='}}
// dirs-error@-3 {{native macro library 'nosuch' ('libnosuch.so') not found}}
// dirs-note-re@-4 {{searched: {{.*}}empty, {{.*}}lib}}

// Tried once: no second diagnostic.
int B = __builtin_ti_test_native_require("nosuch");

// A path (REF-I12): searched next to this file, then in the search
// directories; not found.
int C = __builtin_ti_test_native_require("a/b");
// nodirs-error@-1 {{native macro library 'a/b' not found}}
// nodirs-note-re@-2 {{searched: {{[^,]*}}}}
// dirs-error@-3 {{native macro library 'a/b' not found}}
// dirs-note-re@-4 {{searched: {{.*}}, {{.*}}empty, {{.*}}lib}}
// '\' is a separator only on Windows: elsewhere not a name.
int D = __builtin_ti_test_native_require("a\\b");
// nodirs-error@-1 {{'a\b' is not a library name or path (a name like 'mymacros', which is looked up as 'libmymacros.so', or a path containing '/')}}
// dirs-error@-2 {{'a\b' is not a library name}}
int E = __builtin_ti_test_native_require("");
// nodirs-error@-1 {{'' is not a library name}}
// dirs-error@-2 {{'' is not a library name}}
int Zero = 0;
int F = __builtin_ti_test_native_require(Zero);
// nodirs-error@-1 {{token injection test hook: native_require expects a string literal}}
// dirs-error@-2 {{token injection test hook: native_require expects a string literal}}

#ifdef DIRS
int G = __builtin_ti_test_native_require("bad");
// dirs-error-re@-1 {{cannot load native macro library: {{.*}}libbad.so: {{.+}}}}
int H = __builtin_ti_test_native_require("bad");
static_assert(__builtin_ti_test_native_require("tst") == 1);
#endif

//--- call.cpp
#include <gtl/native.h>

extern "C" tin_result fails(const char *);
extern "C" tin_result fails_silently(const char *);
extern "C" tin_result absent(const char *);
tin_result absent_cxx(const char *);

#ifdef REQUIRE
static_assert(__builtin_ti_test_native_require("tst") == 1);
#endif

const char *A = __builtin_ti_test_native_call_text(absent, "x");
// nolib-error@-1 {{'__builtin_ti_test_native_call_text': no native macro library is loaded; use '-fnative-macro-lib=' or 'std::meta::require_native_library'}}
// cmdline-error@-2 {{'__builtin_ti_test_native_call_text': 'absent' (symbol 'absent') is not defined in a library given with '-fnative-macro-lib='}}
// required-error@-3 {{'__builtin_ti_test_native_call_text': 'absent' (symbol 'absent') is not defined in the native macro libraries required by 'std::meta::require_native_library' or imported modules}}
// badlib-error-re@-4 {{cannot load native macro library: {{.*}}libbad.so: {{.+}}}}
// badlib-error@-5 {{'absent' (symbol 'absent') is not defined in a library given with '-fnative-macro-lib='}}

const char *B = __builtin_ti_test_native_call_text(absent_cxx, "x");
// nolib-error@-1 {{no native macro library is loaded}}
// cmdline-error@-2 {{'absent_cxx' (symbol '_Z10absent_cxxPKc') is not defined in a library given with '-fnative-macro-lib='}}
// required-error@-3 {{'absent_cxx' (symbol '_Z10absent_cxxPKc') is not defined in the native macro libraries required}}
// badlib-error@-4 {{'absent_cxx' (symbol '_Z10absent_cxxPKc') is not defined in a library given with '-fnative-macro-lib='}}

const char *C = __builtin_ti_test_native_call_text(fails, "x");
// nolib-error@-1 {{no native macro library is loaded}}
// cmdline-error@-2 {{token injection test hook: the native function failed: it failed}}
// required-error@-3 {{token injection test hook: the native function failed: it failed}}
// badlib-error@-4 {{'fails' (symbol 'fails') is not defined in a library given with '-fnative-macro-lib='}}
const char *D = __builtin_ti_test_native_call_text(fails_silently, "x");
// nolib-error@-1 {{no native macro library is loaded}}
// cmdline-error@-2 {{token injection test hook: the native function failed: (no message)}}
// required-error@-3 {{token injection test hook: the native function failed: (no message)}}
// badlib-error@-4 {{'fails_silently' (symbol 'fails_silently') is not defined in a library given with '-fnative-macro-lib='}}
const char *E = __builtin_ti_test_native_call_text("fails", "x");
// nolib-error@-1 {{token injection test hook: native_call_text expects a function and a string literal}}
// cmdline-error@-2 {{token injection test hook: native_call_text expects a function and a string literal}}
// required-error@-3 {{token injection test hook: native_call_text expects a function and a string literal}}
// badlib-error@-4 {{token injection test hook: native_call_text expects a function and a string literal}}
