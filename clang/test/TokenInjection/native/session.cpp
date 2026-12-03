// The session of a structured native call: the native function reads the
// argument through handles (seq_size, seq_at, token_kind, token_spelling),
// builds a result (seq_new, seq_append_text, seq_append_seq,
// seq_append_token), sees failures through last_error, and a misused handle
// fails the call. The test client prints the result tokens (a space where
// the text had one or where two tokens would merge).

// REQUIRES: system-linux
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang -shared -fPIC -nostdlib -o %t/libsess.so %t/sess.c
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify \
// RUN:   -fnative-macro-lib=%t/libsess.so %t/main.cpp

//--- sess.c
#include <token_injection_native.h>

static tin_result ok(void) {
  tin_result R = {1, 0};
  return R;
}

static tin_result fail(const char *Msg) {
  tin_result R = {0, Msg};
  return R;
}

static int same(const char *A, const char *B) {
  while (*A && *A == *B)
    ++A, ++B;
  return *A == *B;
}

/* Reverses the tokens of its argument. */
TIN_EXPORT tin_result reverse(const tin_api *Api, tin_seq Args,
                              tin_seq *Result) {
  tin_seq Out = Api->seq_new();
  uint32_t N = Api->seq_size(Args);
  for (uint32_t I = N; I > 0; --I)
    if (!Api->seq_append_token(Out, Api->seq_at(Args, I - 1)))
      return fail("append failed");
  *Result = Out;
  return ok();
}

/* Describes each token: its kind number and spelling, as text. */
TIN_EXPORT tin_result describe(const tin_api *Api, tin_seq Args,
                               tin_seq *Result) {
  static const char *Kinds[] = {"identifier", "keyword", "literal",
                                "punctuator", "annotation", "unknown"};
  tin_seq Out = Api->seq_new();
  uint32_t N = Api->seq_size(Args);
  for (uint32_t I = 0; I < N; ++I) {
    tin_token T = Api->seq_at(Args, I);
    Api->seq_append_text(Out, Kinds[Api->token_kind(T)]);
    Api->seq_append_text(Out, "(");
    Api->seq_append_text(Out, Api->token_spelling(T));
    Api->seq_append_text(Out, ")");
  }
  *Result = Out;
  return ok();
}

/* Builds int f() { return <args>; } <args> from text and sequences. */
TIN_EXPORT tin_result build(const tin_api *Api, tin_seq Args,
                            tin_seq *Result) {
  tin_seq Out = Api->seq_new();
  if (!Api->seq_append_text(Out, "int f() { return") ||
      !Api->seq_append_seq(Out, Args) || !Api->seq_append_text(Out, "; }") ||
      !Api->seq_append_seq(Out, Args))
    return fail("append failed");
  if (Api->version != 3 || Api->size < sizeof(tin_api))
    return fail("wrong version");
  *Result = Out;
  return ok();
}

/* last_error: NULL until a failure; an index out of range is a failure with
   the meaning of std::meta, not a misuse. */
TIN_EXPORT tin_result errors(const tin_api *Api, tin_seq Args,
                             tin_seq *Result) {
  if (Api->last_error())
    return fail("last_error before any failure");
  if (Api->seq_at(Args, 100) != 0)
    return fail("seq_at out of range");
  if (!Api->last_error() ||
      !same(Api->last_error(), "seq_at: index 100 is out of range (size 1)"))
    return fail(Api->last_error() ? Api->last_error() : "no last_error");
  *Result = Api->seq_new();
  return ok();
}

/* A token handle used as a sequence: the call fails. */
TIN_EXPORT tin_result misuse(const tin_api *Api, tin_seq Args,
                             tin_seq *Result) {
  tin_token T = Api->seq_at(Args, 0);
  Api->seq_size(T);
  *Result = Args;
  return ok();
}

/* A reflection handle: none exists yet. */
TIN_EXPORT tin_result reflect(const tin_api *Api, tin_seq Args,
                              tin_seq *Result) {
  (void)Args;
  Api->identifier_of(7);
  *Result = Api->seq_new();
  return ok();
}

TIN_EXPORT tin_result noresult(const tin_api *Api, tin_seq Args,
                               tin_seq *Result) {
  (void)Api, (void)Args, (void)Result;
  return ok();
}

TIN_EXPORT tin_result failing(const tin_api *Api, tin_seq Args,
                              tin_seq *Result) {
  (void)Api, (void)Args, (void)Result;
  return fail("no luck");
}

TIN_EXPORT tin_result text(const char *S) {
  tin_result R = {1, S};
  return R;
}

//--- main.cpp
#include <token_injection_native.h>

extern "C" {
tin_result reverse(const tin_api *, tin_seq, tin_seq *);
tin_result describe(const tin_api *, tin_seq, tin_seq *);
tin_result build(const tin_api *, tin_seq, tin_seq *);
tin_result errors(const tin_api *, tin_seq, tin_seq *);
tin_result misuse(const tin_api *, tin_seq, tin_seq *);
tin_result reflect(const tin_api *, tin_seq, tin_seq *);
tin_result noresult(const tin_api *, tin_seq, tin_seq *);
tin_result failing(const tin_api *, tin_seq, tin_seq *);
tin_result text(const char *);
int notnative(const char *);
tin_result wrongparams(const tin_api *, int, tin_seq *);
}

constexpr bool eq(const char *A, const char *B) {
  return __builtin_strcmp(A, B) == 0;
}

static_assert(eq(__builtin_ti_test_native_call_seq(reverse, "a + 1 ;"),
                 "; 1 +a"));
static_assert(eq(__builtin_ti_test_native_call_seq(reverse, ""), ""));
static_assert(eq(__builtin_ti_test_native_call_seq(describe,
                                                   R"(x int 0x1f "s" ->)"),
                 "identifier(x)keyword(int)literal(0x1f)literal(\"s\")"
                 "punctuator(->)"));
static_assert(eq(__builtin_ti_test_native_call_seq(build, "40 + 2"),
                 "int f() { return 40 + 2; }40 + 2"));
static_assert(eq(__builtin_ti_test_native_call_seq(errors, "x"), ""));

const char *A = __builtin_ti_test_native_call_seq(misuse, "x");
// expected-error@-1 {{token injection test hook: the native function failed: seq_size: 2 is not a handle of a token sequence}}
const char *B = __builtin_ti_test_native_call_seq(reflect, "x");
// expected-error@-1 {{token injection test hook: the native function failed: identifier_of: 7 is not a handle of a reflection}}
const char *C = __builtin_ti_test_native_call_seq(noresult, "x");
// expected-error@-1 {{token injection test hook: the native function failed: result: 0 is not a handle of a token sequence}}
const char *D = __builtin_ti_test_native_call_seq(failing, "x");
// expected-error@-1 {{token injection test hook: the native function failed: no luck}}

// The interface is chosen by the declared signature.
const char *E = __builtin_ti_test_native_call_seq(text, "x");
// expected-error@-1 {{token injection test hook: 'text' does not have the signature 'tin_result(const tin_api *, tin_seq, tin_seq *)'}}
const char *F = __builtin_ti_test_native_call_text(reverse, "x");
// expected-error@-1 {{token injection test hook: 'reverse' does not have the signature 'std::meta::native_result(const char *)'}}
const char *G = __builtin_ti_test_native_call_text(notnative, "x");
// expected-error@-1 {{token injection test hook: 'notnative' does not have the signature 'std::meta::native_result(const char *)'}}
const char *H = __builtin_ti_test_native_call_seq(wrongparams, "x");
// expected-error@-1 {{token injection test hook: 'wrongparams' does not have the signature 'tin_result(const tin_api *, tin_seq, tin_seq *)'}}
static_assert(eq(__builtin_ti_test_native_call_text(text, "as is"), "as is"));
