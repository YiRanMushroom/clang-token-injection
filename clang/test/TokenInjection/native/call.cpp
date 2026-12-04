// std::meta::native_call with a library (NAT-CALL, the GCC implementation's
// X4): the text interface (the source text of the argument in, the tokens of
// the returned text out), the structured interface of token_injection_native.h
// (handles), lookup by the plain name for extern "C" and by the mangled name
// otherwise, a failure as std::meta::exception (from() is the function), and
// the errors of a structured call: an invalid handle, a result that is not a
// sequence, an error reported during the call.

// REQUIRES: system-linux, cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang -shared -fPIC -nostdlib -o %t/libcall.so %t/lib.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -Xclang -fnative-macro-lib=%t/libcall.so -fsyntax-only \
// RUN:   -Xclang -verify -Xclang -verify-ignore-unexpected=note %t/main.cpp

//--- lib.cpp
#include <token_injection_native.h>

static tin_result ok(const char *Text) { return {true, Text}; }
static tin_result fail(const char *Text) { return {false, Text}; }

static char Buf[256];
static char *put(char *O, const char *S) {
  while (*S)
    *O++ = *S++;
  return O;
}

// Text interface: "int <arg> = 42;".
extern "C" TIN_EXPORT tin_result decl(const char *Arg) {
  char *O = put(put(put(Buf, "int "), Arg), " = 42;");
  *O = 0;
  return ok(Buf);
}

// C++ linkage: looked up by the mangled name (the return type is not part
// of it, so tin_result here and std::meta::native_result in main.cpp agree).
namespace n {
TIN_EXPORT tin_result echo(const char *Arg) { return ok(Arg); }
}

// The length of the argument, in decimal.
extern "C" TIN_EXPORT tin_result len(const char *Arg) {
  unsigned N = 0;
  while (Arg[N])
    ++N;
  char *O = Buf + sizeof Buf;
  *--O = 0;
  do
    *--O = char('0' + N % 10);
  while (N /= 10);
  return ok(O);
}

extern "C" TIN_EXPORT tin_result refuse(const char *) { return fail("refused"); }
extern "C" TIN_EXPORT tin_result refuse_silently(const char *) {
  return fail(nullptr);
}

// Structured interface: the tokens of the argument in reverse order.
extern "C" TIN_EXPORT tin_result rev(const tin_api *A, tin_seq Args,
                                     tin_seq *R) {
  tin_seq Out = A->seq_new();
  for (uint32_t I = A->seq_size(Args); I; --I)
    A->seq_append_token(Out, A->seq_at(Args, I - 1));
  *R = Out;
  return ok(nullptr);
}

// The result handle 0: the empty sequence.
extern "C" TIN_EXPORT tin_result none(const tin_api *, tin_seq, tin_seq *) {
  return ok(nullptr);
}

extern "C" TIN_EXPORT tin_result badresult(const tin_api *, tin_seq,
                                           tin_seq *R) {
  *R = 77;
  return ok(nullptr);
}

extern "C" TIN_EXPORT tin_result misuse(const tin_api *A, tin_seq Args,
                                        tin_seq *R) {
  A->seq_size(99);
  *R = Args;
  return ok(nullptr);
}

extern "C" TIN_EXPORT tin_result complain(const tin_api *A, tin_seq Args,
                                          tin_seq *R) {
  A->error_at(A->seq_at(Args, 0), "no thanks");
  *R = Args;
  return ok(nullptr);
}

extern "C" TIN_EXPORT tin_result sfail(const tin_api *, tin_seq, tin_seq *) {
  return fail("structured refusal");
}

//--- main.cpp
#include <meta>
#include <string_view>
#include <token_injection_native.h>

using std::meta::native_call;
using std::meta::native_result;
using std::meta::token_sequence;

extern "C" native_result decl(const char *);
namespace n { native_result echo(const char *); }
extern "C" native_result len(const char *);
extern "C" native_result refuse(const char *);
extern "C" native_result refuse_silently(const char *);
native_result missing(const char *);

extern "C" tin_result rev(const tin_api *, tin_seq, tin_seq *);
extern "C" tin_result none(const tin_api *, tin_seq, tin_seq *);
extern "C" tin_result badresult(const tin_api *, tin_seq, tin_seq *);
extern "C" tin_result misuse(const tin_api *, tin_seq, tin_seq *);
extern "C" tin_result complain(const tin_api *, tin_seq, tin_seq *);
extern "C" tin_result sfail(const tin_api *, tin_seq, tin_seq *);

// Text interface.
static_assert(native_call(^^decl, ^^{ x }) == ^^{ int x = 42; });
static_assert(native_call(^^n::echo, ^^{ a  +  b }) == ^^{ a + b });
// The argument is the written text, comments and spacing kept (15
// characters).
static_assert(native_call(^^len, ^^{ p /* q */ ->  r }) == ^^{ 15 });

// The result is parsed where it is injected.
consteval { std::meta::queue_injection(native_call(^^decl, ^^{ y })); }
static_assert(y == 42);

// A failure is std::meta::exception, from() the native function.
consteval bool fails(std::meta::info Fn, std::string_view Msg) {
  try {
    (void)native_call(Fn, ^^{ x }); // #fails-arg
  } catch (const std::meta::exception &E) {
    return E.what() == Msg && E.from() == Fn;
  }
  return false;
}
static_assert(fails(^^refuse, "refused"));
static_assert(fails(^^refuse_silently, "the native function reported a failure"));
static_assert(fails(^^sfail, "structured refusal"));

// Structured interface: any tokens, interpolations included.
constexpr auto v = ^^{ v };
static_assert(native_call(^^rev, ^^{ a b \(v) }) == ^^{ v b a });
static_assert(native_call(^^none, ^^{ a b }) == ^^{ });

// Errors of a structured call.
constexpr auto e1 = native_call(^^badresult, ^^{ a });
// expected-error@-1 {{'native_call': 'badresult' returned 77, which is not a valid token sequence handle}}
constexpr auto e2 = native_call(^^misuse, ^^{ a });
// expected-error@-1 {{'native_call': 'misuse' used an invalid handle: seq_size: 99 is not a valid token sequence handle}}
// An error reported during the call fails it with that message.
static_assert(fails(^^complain, "no thanks"));
// expected-error@#fails-arg {{no thanks}}

// Not in the library.
constexpr auto e3 = native_call(^^missing, ^^{ a });
// expected-error@-1 {{(symbol '_Z7missingPKc') is not defined in a library given with '-fnative-macro-lib='}}
