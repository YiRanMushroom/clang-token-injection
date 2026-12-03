// Diagnostics from native code at a token (error_at, warning_at, note_at): at
// a token of the argument where it is written, at a token made by
// seq_append_text at the call. An error fails the call with the message of the
// first error, unless the function fails with its own message. depend_on_file
// adds a file to the dependency output, as given.

// REQUIRES: system-linux
// RUN: rm -rf %t && split-file --leading-lines %s %t
// RUN: %clang -shared -fPIC -nostdlib -o %t/libdiag.so %t/diag.c
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify \
// RUN:   -fnative-macro-lib=%t/libdiag.so %t/main.cpp
// The columns (main.cpp has the line numbers of this file).
// RUN: not %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -fnative-macro-lib=%t/libdiag.so %t/main.cpp 2>&1 | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -fnative-macro-lib=%t/libdiag.so -dependency-file %t/dep.d -MT dep.o %t/dep.cpp
// RUN: FileCheck --check-prefix=DEP %s < %t/dep.d
// DEP: dep.o:
// DEP: dep.cpp
// DEP: libdiag.so
// DEP: inputs/native-input.txt

//--- diag.c
#include <token_injection_native.h>

static tin_result ok(void) {
  tin_result R = {1, 0};
  return R;
}

static tin_result fail(const char *Msg) {
  tin_result R = {0, Msg};
  return R;
}

/* An error at the second token, a note at the first. */
TIN_EXPORT tin_result flag(const tin_api *Api, tin_seq Args, tin_seq *Result) {
  Api->error_at(Api->seq_at(Args, 1), "bad token");
  Api->note_at(Api->seq_at(Args, 0), "after this");
  *Result = Args;
  return ok();
}

/* A warning: the call succeeds. */
TIN_EXPORT tin_result warn(const tin_api *Api, tin_seq Args, tin_seq *Result) {
  if (!Api->warning_at(Api->seq_at(Args, 0), "careful"))
    return fail("warning_at failed");
  *Result = Args;
  return ok();
}

/* An error at a token made by seq_append_text. */
TIN_EXPORT tin_result made(const tin_api *Api, tin_seq Args, tin_seq *Result) {
  (void)Args;
  tin_seq Out = Api->seq_new();
  Api->seq_append_text(Out, "x y");
  Api->error_at(Api->seq_at(Out, 1), "made here");
  *Result = Out;
  return ok();
}

TIN_EXPORT tin_result two(const tin_api *Api, tin_seq Args, tin_seq *Result) {
  Api->error_at(Api->seq_at(Args, 0), "first");
  Api->error_at(Api->seq_at(Args, 1), "second");
  *Result = Args;
  return ok();
}

TIN_EXPORT tin_result own(const tin_api *Api, tin_seq Args, tin_seq *Result) {
  (void)Result;
  Api->error_at(Api->seq_at(Args, 0), "reported");
  return fail("own message");
}

TIN_EXPORT tin_result badhandle(const tin_api *Api, tin_seq Args,
                                tin_seq *Result) {
  if (Api->error_at(99, "never shown"))
    return fail("error_at accepted an invalid handle");
  *Result = Args;
  return ok();
}

/* A null or empty path is ignored. */
TIN_EXPORT tin_result dep(const tin_api *Api, tin_seq Args, tin_seq *Result) {
  if (!Api->depend_on_file("inputs/native-input.txt") ||
      !Api->depend_on_file(0) || !Api->depend_on_file(""))
    return fail("depend_on_file failed");
  *Result = Args;
  return ok();
}

//--- main.cpp
#include <token_injection_native.h>

extern "C" {
tin_result flag(const tin_api *, tin_seq, tin_seq *);
tin_result warn(const tin_api *, tin_seq, tin_seq *);
tin_result made(const tin_api *, tin_seq, tin_seq *);
tin_result two(const tin_api *, tin_seq, tin_seq *);
tin_result own(const tin_api *, tin_seq, tin_seq *);
tin_result badhandle(const tin_api *, tin_seq, tin_seq *);
}

constexpr bool eq(const char *A, const char *B) {
  return __builtin_strcmp(A, B) == 0;
}

const char *A = __builtin_ti_test_native_call_seq(flag,
    "a bb c");
// expected-error@-1 {{bad token}}
// expected-note@-2 {{after this}}
// expected-error@-4 {{token injection test hook: the native function failed: bad token}}
// CHECK: main.cpp:[[@LINE-4]]:8: error: bad token
// CHECK: main.cpp:[[@LINE-5]]:6: note: after this
// CHECK: main.cpp:[[@LINE-7]]:17: error: token injection test hook: the native function failed: bad token

static_assert(eq(__builtin_ti_test_native_call_seq(warn,
                                                   "w"), "w"));
// expected-warning@-1 {{careful}}
// CHECK: main.cpp:[[@LINE-2]]:53: warning: careful

const char *B = __builtin_ti_test_native_call_seq(made,
    "z");
// expected-error@-2 {{token injection test hook: the native function failed: made here}}
// expected-error@-3 {{made here}}
// CHECK: main.cpp:[[@LINE-4]]:17: error: made here

const char *C = __builtin_ti_test_native_call_seq(two,
    "p q");
// expected-error@-1 {{first}}
// expected-error@-2 {{second}}
// expected-error@-4 {{token injection test hook: the native function failed: first}}

const char *D = __builtin_ti_test_native_call_seq(own,
    "r");
// expected-error@-1 {{reported}}
// expected-error@-3 {{token injection test hook: the native function failed: own message}}

const char *E = __builtin_ti_test_native_call_seq(badhandle, "s");
// expected-error@-1 {{token injection test hook: the native function failed: error_at: 99 is not a handle of a token}}

//--- dep.cpp
// expected-no-diagnostics
#include <token_injection_native.h>

extern "C" tin_result dep(const tin_api *, tin_seq, tin_seq *);
static_assert(__builtin_strcmp(__builtin_ti_test_native_call_seq(dep, "d"),
                               "d") == 0);
