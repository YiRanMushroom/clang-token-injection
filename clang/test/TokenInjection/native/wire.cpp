// Lists and value tokens of the structured native interface (NAT-WIRE), on
// the C table: list_new / list_append / list_size / list_at, token_value of a
// constant reflection's entity token and of a wire token
// (std::meta::wire_token), seq_append_value of an arithmetic and of a wire
// type, and the failure messages (as the GCC implementation). The C++ layer
// and the round trips through invoke are the example's test structured_wire
// (clang/utils/token-injection/example).

// REQUIRES: system-linux, cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang -shared -fPIC -nostdlib -o %t/libwire.so %t/wire.c
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -Xclang -fnative-macro-lib=%t/libwire.so -fsyntax-only \
// RUN:   -Xclang -verify %t/main.cpp

//--- wire.c
#include <gtl/native.h>

static tin_result ok(void) {
  tin_result R = {1, 0};
  return R;
}
static tin_result fail(const char *Msg) {
  tin_result R = {0, Msg};
  return R;
}

/* Text built in a buffer: seq_append_text lexes each piece on its own. */
static char Buf[1024];
static unsigned Len;
static void put(const char *S) {
  while (*S && Len + 1 < sizeof Buf)
    Buf[Len++] = *S++;
  Buf[Len] = 0;
}
static void putNum(long long N) {
  char D[24];
  char *P = D + sizeof D;
  int Neg = N < 0;
  unsigned long long U = Neg ? -(unsigned long long)N : (unsigned long long)N;
  *--P = 0;
  do
    *--P = (char)('0' + U % 10);
  while (U /= 10);
  if (Neg)
    *--P = '-';
  put(P);
}
static void flush(const tin_api *A, tin_seq S) {
  A->seq_append_text(S, Buf);
  Len = 0;
  Buf[0] = 0;
}
/* constexpr const char *NAME = "<last_error>"; */
static void error(const tin_api *A, tin_seq S, const char *Name) {
  put("constexpr const char *");
  put(Name);
  put(" = \"");
  put(A->last_error());
  put("\";");
  flush(A, S);
}
static tin_value integer(long long I) {
  tin_value V = {TIN_VALUE_INT, 0, {0}};
  V.v.i = I;
  return V;
}

/* A list of 5, "ab" and an empty list: its size, the elements back, an index
   out of range, an invalid handle. */
TIN_EXPORT tin_result lists(const tin_api *A, tin_seq Args, tin_seq *Result) {
  tin_seq Out = A->seq_new();
  tin_list L = A->list_new(), Inner = A->list_new();
  tin_value V = integer(5), S = {TIN_VALUE_STRING, 0, {0}},
            In = {TIN_VALUE_LIST, Inner, {0}}, R;
  S.v.s = "ab";
  (void)Args;
  if (!A->list_append(L, &V) || !A->list_append(L, &S) ||
      !A->list_append(L, &In))
    return fail(A->last_error());
  put("constexpr long long size = ");
  putNum(A->list_size(L));
  put("; constexpr long long first = ");
  if (!A->list_at(L, 0, &R) || R.kind != TIN_VALUE_INT)
    return fail("list_at 0");
  putNum(R.v.i);
  put("; constexpr const char *second = \"");
  if (!A->list_at(L, 1, &R) || R.kind != TIN_VALUE_STRING)
    return fail("list_at 1");
  put(R.v.s);
  put("\"; constexpr long long inner = ");
  if (!A->list_at(L, 2, &R) || R.kind != TIN_VALUE_LIST)
    return fail("list_at 2");
  putNum(A->list_size(R.handle));
  put(";");
  flush(A, Out);
  if (A->list_at(L, 3, &R))
    return fail("list_at 3 succeeded");
  error(A, Out, "range");
  *Result = Out;
  return ok();
}

/* An invalid list handle fails the call. */
TIN_EXPORT tin_result badlist(const tin_api *A, tin_seq Args,
                              tin_seq *Result) {
  (void)Args;
  (void)Result;
  A->list_size(12345);
  return ok();
}

/* \(reflect_constant(42)) \(reflect_constant(2.5)) \(reflect_constant(true))
   \(^^int) \(wire_token(pt{3, 4})): the values of the tokens. */
TIN_EXPORT tin_result values(const tin_api *A, tin_seq Args,
                             tin_seq *Result) {
  tin_seq Out = A->seq_new();
  tin_value V, X;
  long long XY;
  if (!A->token_value(A->seq_at(Args, 0), &V) || V.kind != TIN_VALUE_INT)
    return fail("token_value 0");
  put("constexpr long long i = ");
  putNum(V.v.i);
  if (!A->token_value(A->seq_at(Args, 1), &V) || V.kind != TIN_VALUE_DOUBLE)
    return fail("token_value 1");
  put("; constexpr long long d4 = ");
  putNum((long long)(V.v.d * 4));
  if (!A->token_value(A->seq_at(Args, 2), &V) || V.kind != TIN_VALUE_BOOL)
    return fail("token_value 2");
  put("; constexpr long long b = ");
  putNum(V.v.i);
  put(";");
  flush(A, Out);
  if (A->token_value(A->seq_at(Args, 3), &V))
    return fail("token_value 3 succeeded");
  error(A, Out, "notvalue");
  /* The wire token (wire format 2): the check value, the qualified name,
     then x and y. */
  if (!A->token_value(A->seq_at(Args, 4), &V) || V.kind != TIN_VALUE_LIST ||
      A->list_size(V.handle) != 4)
    return fail("token_value 4");
  put("constexpr long long checked = ");
  if (!A->list_at(V.handle, 0, &X) || X.kind != TIN_VALUE_UINT)
    return fail("check value");
  putNum(X.v.u != 0);
  if (!A->list_at(V.handle, 1, &X) || X.kind != TIN_VALUE_STRING ||
      X.v.s[0] != 'p' || X.v.s[1] != 't' || X.v.s[2])
    return fail("name");
  put("; constexpr long long xy = ");
  if (!A->list_at(V.handle, 2, &X) || X.kind != TIN_VALUE_INT)
    return fail("x");
  XY = X.v.i * 10;
  if (!A->list_at(V.handle, 3, &X) || X.kind != TIN_VALUE_INT)
    return fail("y");
  putNum(XY + X.v.i);
  put(";");
  flush(A, Out);
  *Result = Out;
  return ok();
}

/* seq_append_value: long 7, pt{5, 6} from a list, and the failures. */
TIN_EXPORT tin_result append(const tin_api *A, tin_seq Args,
                             tin_seq *Result) {
  tin_seq Out = A->seq_new(), Scratch = A->seq_new();
  tin_value In[1], R;
  tin_info Pt, Long, Void;
  tin_list L = A->list_new(), Bad = A->list_new();
  tin_value Seven = integer(7), Five = integer(5), Six = integer(6),
            Check = {TIN_VALUE_UINT, 0, {0}}, Name = {TIN_VALUE_STRING, 0, {0}},
            Lv = {TIN_VALUE_LIST, L, {0}}, Bv = {TIN_VALUE_LIST, Bad, {0}};
  (void)Args;
  Name.v.s = "pt";
  In[0].kind = TIN_VALUE_STRING;
  In[0].v.s = "pt";
  if (!A->invoke("lookup", In, 1, &R))
    return fail(A->last_error());
  Pt = R.handle;
  In[0].v.s = "long";
  if (!A->invoke("lookup", In, 1, &R))
    return fail(A->last_error());
  Long = R.handle;
  In[0].v.s = "void";
  if (!A->invoke("lookup", In, 1, &R))
    return fail(A->last_error());
  Void = R.handle;

  A->seq_append_text(Out, "constexpr long lv = ");
  if (!A->seq_append_value(Out, Long, &Seven))
    return fail(A->last_error());
  A->seq_append_text(Out, ";");

  /* Unchecked (0), the qualified name, then x and y. */
  A->list_append(L, &Check);
  A->list_append(L, &Name);
  A->list_append(L, &Five);
  A->list_append(L, &Six);
  A->seq_append_text(Out, "constexpr pt pv = ");
  if (!A->seq_append_value(Out, Pt, &Lv))
    return fail(A->last_error());
  A->seq_append_text(Out, ";");

  if (A->seq_append_value(Scratch, Pt, &Seven))
    return fail("a scalar for a wire type succeeded");
  error(A, Out, "notlist");
  if (A->seq_append_value(Scratch, Void, &Seven))
    return fail("void succeeded");
  error(A, Out, "notarith");
  /* A check value of 1 does not match. */
  Check.v.u = 1;
  A->list_append(Bad, &Check);
  A->list_append(Bad, &Name);
  A->list_append(Bad, &Five);
  A->list_append(Bad, &Six);
  if (A->seq_append_value(Scratch, Pt, &Bv))
    return fail("a wrong check value succeeded");
  error(A, Out, "mismatch");
  *Result = Out;
  return ok();
}

//--- main.cpp
#include <meta>
#include <string_view>
#include <gtl/native.h>
#include <gtl/wire>

using std::meta::native_call;
using sv = std::string_view;

extern "C" {
tin_result lists(const tin_api *, tin_seq, tin_seq *);
tin_result badlist(const tin_api *, tin_seq, tin_seq *);
tin_result values(const tin_api *, tin_seq, tin_seq *);
tin_result append(const tin_api *, tin_seq, tin_seq *);
}

struct pt {
  int x;
  int y;
  TIN_WIRE((pt), x, y)
};

consteval { std::meta::queue_injection(native_call(^^lists, ^^{})); }
static_assert(size == 3 && first == 5 && sv(second) == "ab" && inner == 0);
static_assert(sv(range) == "list_at: index out of range");

consteval {
  constexpr pt P{3, 4};
  std::meta::queue_injection(native_call(
      ^^values, ^^{ \(std::meta::reflect_constant(42))
                    \(std::meta::reflect_constant(2.5))
                    \(std::meta::reflect_constant(true)) \(^^int)
                    \(std::meta::wire_token(P)) }));
}
static_assert(i == 42 && d4 == 10 && b == 1 && checked == 1 && xy == 34);
static_assert(sv(notvalue) ==
              "token_value: not a value token of a scalar or wire type");

consteval { std::meta::queue_injection(native_call(^^append, ^^{})); }
static_assert(lv == 7 && pv.x == 5 && pv.y == 6);
static_assert(sv(notlist) == "seq_append_value: a list expected for a wire "
                             "type");
static_assert(sv(notarith) == "seq_append_value: 'void' is neither a wire "
                              "type nor arithmetic");
static_assert(sv(mismatch).starts_with(
                  "seq_append_value: wire: pt: check value 1 does not match ") &&
              sv(mismatch).ends_with(" (the element types differ)"));

constexpr auto e = native_call(^^badlist, ^^{});
// expected-error@-1 {{'native_call': 'badlist' used an invalid handle: list_size: 12345 is not a valid list handle}}
