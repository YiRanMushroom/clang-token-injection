// invoke (std::meta functions by name, and lookup) and invoke_info (any
// constexpr function by reflection) of the structured native interface
// (NAT-INVOKE): arguments and results as tin_value, arrays, the access
// contexts, unique reflection handles, and the failure messages.

// REQUIRES: system-linux, cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang -shared -fPIC -nostdlib -o %t/libinv.so %t/inv.c
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -Xclang -fnative-macro-lib=%t/libinv.so -fsyntax-only \
// RUN:   -Xclang -verify %t/main.cpp

//--- inv.c
#include <token_injection_native.h>

static tin_result ok(void) {
  tin_result R = {1, 0};
  return R;
}
static tin_result fail(const char *Msg) {
  tin_result R = {0, Msg};
  return R;
}
static tin_value info(tin_info R) {
  tin_value V = {TIN_VALUE_INFO, R, {0}};
  return V;
}
static void number(const tin_api *A, tin_seq S, unsigned long long N) {
  char Buf[24];
  char *P = Buf + sizeof Buf;
  *--P = 0;
  do
    *--P = (char)('0' + N % 10);
  while (N /= 10);
  A->seq_append_text(S, P);
}
static tin_info entity(const tin_api *A, tin_seq Args, uint32_t I) {
  return A->token_entity(A->seq_at(Args, I));
}

/* is_public, size_of, identifier_of (a string_view result), the non-static
   data members in the three access contexts, lookup (the same handle as the
   entity token), invoke_info of a user function, and a reflect_constant
   argument passed as its value. */
TIN_EXPORT tin_result facts(const tin_api *A, tin_seq Args, tin_seq *Result) {
  tin_info S = entity(A, Args, 0), Priv = entity(A, Args, 1);
  tin_info Twice = entity(A, Args, 2);
  tin_seq Out = A->seq_new();
  tin_value In[2], R;

  In[0] = info(Priv);
  if (!A->invoke("is_public", In, 1, &R) || R.kind != TIN_VALUE_BOOL)
    return fail(A->last_error());
  number(A, Out, R.v.i);

  In[0] = info(S);
  if (!A->invoke("size_of", In, 1, &R) || R.kind != TIN_VALUE_UINT)
    return fail(A->last_error());
  number(A, Out, R.v.u);

  if (!A->invoke("identifier_of", In, 1, &R) || R.kind != TIN_VALUE_STRING)
    return fail(A->last_error());
  A->seq_append_text(Out, R.v.s);

  for (int64_t Access = 0; Access != 3; ++Access) {
    In[1].kind = TIN_VALUE_ACCESS;
    In[1].handle = 0;
    In[1].v.i = Access;
    if (!A->invoke("nonstatic_data_members_of", In, 2, &R) ||
        R.kind != TIN_VALUE_ARRAY)
      return fail(A->last_error());
    number(A, Out, A->array_size(R.handle));
  }

  In[0].kind = TIN_VALUE_STRING;
  In[0].handle = 0;
  In[0].v.s = "ns::S";
  if (!A->invoke("lookup", In, 1, &R) || R.kind != TIN_VALUE_INFO)
    return fail(A->last_error());
  number(A, Out, R.handle == S);

  In[0].kind = TIN_VALUE_INT;
  In[0].v.i = 21;
  if (!A->invoke_info(Twice, In, 1, &R) || R.kind != TIN_VALUE_INT)
    return fail(A->last_error());
  number(A, Out, (unsigned long long)R.v.i);

  /* reflect_constant (6) by name gives a value reflection; passed to
     twice (long long) it is the value. */
  In[0].kind = TIN_VALUE_INT;
  In[0].v.i = 6;
  if (!A->invoke("reflect_constant", In, 1, &R) || R.kind != TIN_VALUE_INFO)
    return fail(A->last_error());
  In[0] = info(R.handle);
  if (!A->invoke_info(Twice, In, 1, &R) || R.kind != TIN_VALUE_INT)
    return fail(A->last_error());
  number(A, Out, (unsigned long long)R.v.i);

  *Result = Out;
  return ok();
}

/* The failure of invoke_info, as the call's failure. */
TIN_EXPORT tin_result nomatch(const tin_api *A, tin_seq Args,
                              tin_seq *Result) {
  tin_value In = {TIN_VALUE_STRING, 0, {0}}, R;
  In.v.s = "x";
  (void)Result;
  if (A->invoke_info(entity(A, Args, 0), &In, 1, &R))
    return fail("twice (\"x\") succeeded");
  return fail(A->last_error());
}

TIN_EXPORT tin_result nolookup(const tin_api *A, tin_seq Args,
                               tin_seq *Result) {
  tin_value In = {TIN_VALUE_STRING, 0, {0}}, R;
  In.v.s = "ns::nope";
  (void)Args, (void)Result;
  if (A->invoke("lookup", &In, 1, &R))
    return fail("lookup succeeded");
  return fail(A->last_error());
}

//--- main.cpp
#include <meta>
#include <string_view>
#include <token_injection_native.h>

using std::meta::native_call;

extern "C" {
tin_result facts(const tin_api *, tin_seq, tin_seq *);
tin_result nomatch(const tin_api *, tin_seq, tin_seq *);
tin_result nolookup(const tin_api *, tin_seq, tin_seq *);
}

namespace ns {
struct S {
  int a;
  long b;

private:
  int c;
  friend consteval void probe();
};
} // namespace ns

constexpr long long twice(long long X) { return 2 * X; }

// is_public(c), size_of(S), identifier_of(S), members unchecked /
// unprivileged / current, lookup == entity, twice(21), twice(value 6).
static_assert(native_call(^^facts, ^^{ \(^^ns::S) \(^^ns::S::c) \(^^twice) }) ==
              ^^{ 0 24 S 3 2 2 1 42 12 });

consteval bool fails(std::meta::info Fn, std::string_view Msg) {
  try {
    (void)native_call(Fn, ^^{ \(^^twice) });
  } catch (const std::meta::exception &E) {
    return E.what() == Msg;
  }
  return false;
}
static_assert(fails(^^nomatch, "invoke_info: twice: no overload matches "
                               "these arguments (deduction or conversion "
                               "failed)"));
static_assert(fails(^^nolookup, "invoke: lookup: ns::nope: 'nope' not found"));
// expected-no-diagnostics
