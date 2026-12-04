// invoke (std::meta functions by name, and lookup) and invoke_info (any
// constexpr function by reflection) of the structured native interface
// (NAT-INVOKE): arguments and results as tin_value, arrays, the access
// contexts (current () is the function that calls native_call), unique
// reflection handles, a std::source_location result ("file:line:column"), and
// the failure messages (reflections shown by their display string).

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

/* substitute (template_of (S<int, 3>), template_arguments_of (S<int, 3>))
   by name: an ARRAY argument; 1 if it is S<int, 3> again. */
TIN_EXPORT tin_result resub(const tin_api *A, tin_seq Args, tin_seq *Result) {
  tin_info Spec = entity(A, Args, 0);
  tin_value In[2], R;
  In[0] = info(Spec);
  if (!A->invoke("template_of", In, 1, &R) || R.kind != TIN_VALUE_INFO)
    return fail(A->last_error());
  In[0] = info(R.handle);
  In[1] = info(Spec);
  if (!A->invoke("template_arguments_of", &In[1], 1, &R) ||
      R.kind != TIN_VALUE_ARRAY)
    return fail(A->last_error());
  In[1] = R;
  if (!A->invoke("substitute", In, 2, &R) || R.kind != TIN_VALUE_INFO)
    return fail(A->last_error());
  *Result = A->seq_new();
  number(A, *Result, R.handle == Spec);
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

/* nonstatic_data_members_of (S, access_context::current ()). */
TIN_EXPORT tin_result current(const tin_api *A, tin_seq Args,
                              tin_seq *Result) {
  tin_value In[2], R;
  In[0] = info(entity(A, Args, 0));
  In[1].kind = TIN_VALUE_ACCESS;
  In[1].handle = 0;
  In[1].v.i = TIN_ACCESS_CURRENT;
  if (!A->invoke("nonstatic_data_members_of", In, 2, &R) ||
      R.kind != TIN_VALUE_ARRAY)
    return fail(A->last_error());
  *Result = A->seq_new();
  number(A, *Result, A->array_size(R.handle));
  return ok();
}

/* source_location_of (S): the file name without its directory, the line and
   the column, as tokens. */
TIN_EXPORT tin_result where(const tin_api *A, tin_seq Args, tin_seq *Result) {
  tin_value In = info(entity(A, Args, 0)), R;
  char Buf[64];
  const char *S;
  unsigned N = 0;
  if (!A->invoke("source_location_of", &In, 1, &R) ||
      R.kind != TIN_VALUE_STRING)
    return fail(A->last_error());
  for (S = R.v.s; *S; ++S)
    if (*S == '/')
      R.v.s = S + 1;
  for (S = R.v.s; *S && N + 1 < sizeof Buf; ++S)
    Buf[N++] = *S == ':' ? ' ' : *S;
  Buf[N] = 0;
  *Result = A->seq_new();
  A->seq_append_text(*Result, Buf);
  return ok();
}

/* offset_of (m): a std::meta::member_offset result is INT, in bits. */
TIN_EXPORT tin_result bits(const tin_api *A, tin_seq Args, tin_seq *Result) {
  tin_value In = info(entity(A, Args, 0)), R;
  if (!A->invoke("offset_of", &In, 1, &R) || R.kind != TIN_VALUE_INT)
    return fail(A->last_error());
  *Result = A->seq_new();
  number(A, *Result, (unsigned long long)R.v.i);
  return ok();
}

/* invoke_info (first entity, the others as INFO arguments): the failure. */
TIN_EXPORT tin_result infofail(const tin_api *A, tin_seq Args,
                               tin_seq *Result) {
  uint32_t N = A->seq_size(Args);
  tin_value In = info(N > 1 ? entity(A, Args, 1) : 0), R;
  (void)Result;
  if (A->invoke_info(entity(A, Args, 0), &In, N - 1, &R))
    return fail("invoke_info succeeded");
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
tin_result current(const tin_api *, tin_seq, tin_seq *);
tin_result where(const tin_api *, tin_seq, tin_seq *);
tin_result bits(const tin_api *, tin_seq, tin_seq *);
tin_result infofail(const tin_api *, tin_seq, tin_seq *);
tin_result resub(const tin_api *, tin_seq, tin_seq *);
}

namespace ns {
struct S {
  int a;
  long b;

private:
  int c;
  friend consteval std::meta::token_sequence probe();
};

struct T {
  int get() const;
};

// current () in a friend of S: the private member too.
consteval std::meta::token_sequence probe() {
  return native_call(^^current, ^^{ \(^^S) });
}
} // namespace ns

constexpr long long twice(long long X) { return 2 * X; }

// is_public(c), size_of(S), identifier_of(S), members unchecked /
// unprivileged / current, lookup == entity, twice(21), twice(value 6).
// ^^ns::S::c is access-checked (as GCC): the private member from an unchecked
// query.
constexpr std::meta::info C = std::meta::nonstatic_data_members_of(
    ^^ns::S, std::meta::access_context::unchecked())[2];
static_assert(native_call(^^facts, ^^{ \(^^ns::S) \(C) \(^^twice) }) ==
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

// access_context::current () is the function that calls native_call; at
// namespace scope the global namespace.
static_assert(ns::probe() == ^^{ 3 });
static_assert(native_call(^^current, ^^{ \(^^ns::S) }) == ^^{ 2 });

// std::source_location: "file:line:column" (struct S is at line 19).
static_assert(native_call(^^where, ^^{ \(^^ns::S) }) == ^^{ main.cpp 19 8 });

// An array argument, at namespace scope.
template <class T, int N> struct Tpl {};
static_assert(native_call(^^resub, ^^{ \(^^Tpl<int, 3>) }) == ^^{ 1 });

// std::meta::member_offset: the bits (S::b is at byte 8).
static_assert(native_call(^^bits, ^^{ \(^^ns::S::b) }) == ^^{ 64 });

consteval bool infoFails(std::meta::token_sequence Args, std::string_view Msg) {
  try {
    (void)native_call(^^infofail, Args);
  } catch (const std::meta::exception &E) {
    return E.what() == Msg;
  }
  return false;
}
static_assert(infoFails(^^{ \(^^int) }, "invoke_info: int: 'int' is not a "
                                         "function or function template"));
static_assert(infoFails(^^{ \(^^twice) \(^^int) },
                        "invoke_info: twice: argument 1: 'int' is not a "
                        "reflection of a value, object, variable or "
                        "enumerator"));
static_assert(infoFails(^^{ \(^^ns::T::get) },
                        "invoke_info: ns::T::get: 'ns::T::get' is a "
                        "non-static member function"));
// expected-no-diagnostics
