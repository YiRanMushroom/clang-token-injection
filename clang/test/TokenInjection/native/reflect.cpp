// The reflection functions of the structured native interface (NAT-REFL):
// entity tokens cross as reflection handles (token_entity), the queries have
// the semantics of the std::meta functions of the same names (the member
// queries with unchecked access), a failed precondition is a failure of the
// callback with the GCC implementation's message in last_error, and
// seq_append_entity makes the entity token \(r).

// REQUIRES: system-linux, cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang -shared -fPIC -nostdlib -o %t/librefl.so %t/refl.c
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -Xclang -fnative-macro-lib=%t/librefl.so -fsyntax-only \
// RUN:   -Xclang -verify %t/main.cpp

//--- refl.c
#include <token_injection_native.h>

static tin_result ok(void) {
  tin_result R = {1, 0};
  return R;
}

static tin_result fail(const char *Msg) {
  tin_result R = {0, Msg};
  return R;
}

/* The reflection behind the first token of Args. */
static tin_info first(const tin_api *A, tin_seq Args) {
  return A->token_entity(A->seq_at(Args, 0));
}

static void number(const tin_api *A, tin_seq S, unsigned N) {
  char Buf[16];
  char *P = Buf + sizeof Buf;
  *--P = 0;
  do
    *--P = (char)('0' + N % 10);
  while (N /= 10);
  A->seq_append_text(S, P);
}

/* The predicates, as numbers. */
TIN_EXPORT tin_result preds(const tin_api *A, tin_seq Args, tin_seq *Result) {
  tin_info R = first(A, Args);
  if (!R)
    return fail("not an entity token");
  tin_seq Out = A->seq_new();
  number(A, Out, A->has_identifier(R));
  number(A, Out, A->is_type(R));
  number(A, Out, A->is_class_type(R));
  number(A, Out, A->is_namespace(R));
  number(A, Out, A->is_function(R));
  number(A, Out, A->is_variable(R));
  number(A, Out, A->is_nonstatic_data_member(R));
  number(A, Out, A->is_class_member(R));
  *Result = Out;
  return ok();
}

/* identifier_of and display_string_of, lexed. */
TIN_EXPORT tin_result names(const tin_api *A, tin_seq Args, tin_seq *Result) {
  tin_info R = first(A, Args);
  tin_seq Out = A->seq_new();
  A->seq_append_text(Out, A->identifier_of(R));
  A->seq_append_text(Out, "|");
  A->seq_append_text(Out, A->display_string_of(R));
  *Result = Out;
  return ok();
}

/* type_of, parent_of, dealias as entity tokens. */
TIN_EXPORT tin_result related(const tin_api *A, tin_seq Args,
                              tin_seq *Result) {
  tin_seq Out = A->seq_new();
  A->seq_append_entity(Out, A->type_of(first(A, Args)));
  A->seq_append_entity(Out, A->parent_of(first(A, Args)));
  A->seq_append_entity(Out, A->dealias(A->token_entity(A->seq_at(Args, 1))));
  *Result = Out;
  return ok();
}

/* The identifiers of the non-static data members, then the number of
   members (asked with no room first). */
TIN_EXPORT tin_result fields(const tin_api *A, tin_seq Args, tin_seq *Result) {
  tin_info R = first(A, Args);
  tin_info M[8];
  uint32_t N = A->nonstatic_data_members_of(R, M, 8);
  if (N == UINT32_MAX)
    return fail(A->last_error());
  tin_seq Out = A->seq_new();
  for (uint32_t I = 0; I < N && I < 8; ++I)
    A->seq_append_text(Out, A->identifier_of(M[I]));
  number(A, Out, A->members_of(R, 0, 0) > N);
  *Result = Out;
  return ok();
}

/* Failed preconditions: the messages of last_error, one per line. */
TIN_EXPORT tin_result errors(const tin_api *A, tin_seq Args, tin_seq *Result) {
  tin_info R = first(A, Args);
  tin_seq Out = A->seq_new();
  if (A->type_of(R) != 0)
    return fail("type_of of a namespace");
  A->seq_append_text(Out, A->last_error());
  if (A->identifier_of(A->token_entity(A->seq_at(Args, 1))) != 0)
    return fail("identifier_of of int");
  A->seq_append_text(Out, A->last_error());
  if (A->nonstatic_data_members_of(R, 0, 0) != UINT32_MAX)
    return fail("nonstatic_data_members_of of a namespace");
  A->seq_append_text(Out, A->last_error());
  /* A token that is not an entity token has no reflection. */
  if (A->token_entity(A->seq_at(Args, 2)) != 0)
    return fail("token_entity of an identifier");
  *Result = Out;
  return ok();
}

/* A reflection handle used as a token: an invalid handle. */
TIN_EXPORT tin_result wrong(const tin_api *A, tin_seq Args, tin_seq *Result) {
  tin_info R = first(A, Args);
  A->token_kind(R);
  *Result = Args;
  return ok();
}

//--- main.cpp
#include <meta>
#include <token_injection_native.h>

using std::meta::native_call;

extern "C" {
tin_result preds(const tin_api *, tin_seq, tin_seq *);
tin_result names(const tin_api *, tin_seq, tin_seq *);
tin_result related(const tin_api *, tin_seq, tin_seq *);
tin_result fields(const tin_api *, tin_seq, tin_seq *);
tin_result errors(const tin_api *, tin_seq, tin_seq *);
tin_result wrong(const tin_api *, tin_seq, tin_seq *);
}

namespace ns {
struct S {
  int a;
  static int s;
  long b;
  void f();
};
using Alias = S;
} // namespace ns

// has_identifier is_type is_class_type is_namespace is_function is_variable
// is_nonstatic_data_member is_class_member
static_assert(native_call(^^preds, ^^{ \(^^ns::S) }) ==
              ^^{ 1 1 1 0 0 0 0 0 });
static_assert(native_call(^^preds, ^^{ \(^^ns::S::a) }) ==
              ^^{ 1 0 0 0 0 0 1 1 });
static_assert(native_call(^^preds, ^^{ \(^^ns) }) == ^^{ 1 0 0 1 0 0 0 0 });
static_assert(native_call(^^preds, ^^{ \(^^ns::S::f) }) ==
              ^^{ 1 0 0 0 1 0 0 1 });
static_assert(native_call(^^preds, ^^{ \(^^int) }) == ^^{ 0 1 0 0 0 0 0 0 });

static_assert(native_call(^^names, ^^{ \(^^ns::S) }) == ^^{ S | ns::S });

static_assert(native_call(^^related, ^^{ \(^^ns::S::a) \(^^ns::Alias) }) ==
              ^^{ \(^^int) \(^^ns::S) \(^^ns::S) });

// Declaration order; members_of has more (s, f, the special members).
static_assert(native_call(^^fields, ^^{ \(^^ns::S) }) == ^^{ a b 1 });

static_assert(native_call(^^errors, ^^{ \(^^ns) \(^^int) x }) ==
              ^^{ type_of: reflection does not have a type
                  identifier_of: reflection with has_identifier false
                  nonstatic_data_members_of: not a complete class type });

constexpr auto e = native_call(^^wrong, ^^{ \(^^int) });
// expected-error@-1 {{'native_call': 'wrong' used an invalid handle: token_kind: 3 is not a valid token handle}}
