// Converted from gcc/testsuite/g++.dg/token-injection/native-call-structured.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fnative-call -I %S/Inputs -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// X4 structured interface (user decision 2026-12-02): a native function
// declared  tin_result fn (const tin_api *, tin_seq, tin_seq *)  of
// token_injection_native.h gets its argument as a handle, so the argument
// may contain interpolations; the compiler picks the interface from the
// declaration.  The call itself needs a library (CTest of
// contrib/token-injection/example); here: selection and signature checks.

#include <meta>
// clang: the header is a resource header of Clang.
#include <token_injection_native.h>

using std::meta::native_call;

extern "C" tin_result s1 (const tin_api *, tin_seq, tin_seq *);
tin_result s2 (const tin_api *, tin_seq, tin_seq *);
std::meta::native_result s3 (const tin_api *, uint32_t, uint32_t *);

constexpr auto x = ^^{ x };
struct P { int a; };

// Accepted, with an interpolation in the argument (no source_text_of
// check), and then not found.
constexpr auto u1 = native_call (^^s1, ^^{ \(^^P) \(x) }); // expected-error {{no native macro library is loaded}}
constexpr auto u2 = native_call (^^s2, ^^{ a } + ^^{ b }); // expected-error {{no native macro library is loaded}}
constexpr auto u3 = native_call (^^s3, std::meta::tokenize ("a")); // expected-error {{no native macro library is loaded}}

// Not the structured signature: the text interface's source text rule
// applies first, then the signature check.
tin_result t1 (tin_api *, tin_seq, tin_seq *);
tin_result t2 (const tin_api *, int, tin_seq *);
tin_result t3 (const tin_api *, tin_seq, const tin_seq *);
tin_result t4 (const tin_api *, tin_seq, uint64_t *);
tin_result t5 (const tin_api *, tin_seq);
int t6 (const tin_api *, tin_seq, tin_seq *);
namespace n { struct tin_api; }
tin_result t7 (const n::tin_api *, tin_seq, tin_seq *);

constexpr auto v1 = native_call (^^t1, ^^{ }); // expected-error {{does not have the signature 'std::meta::native_result(const char*)' or 'tin_result(const tin_api*, tin_seq, tin_seq*)'}}
constexpr auto v2 = native_call (^^t2, ^^{ }); // expected-error {{does not have the signature}}
constexpr auto v3 = native_call (^^t3, ^^{ }); // expected-error {{does not have the signature}}
constexpr auto v4 = native_call (^^t4, ^^{ }); // expected-error {{does not have the signature}}
constexpr auto v5 = native_call (^^t5, ^^{ }); // expected-error {{does not have the signature}}
constexpr auto v6 = native_call (^^t6, ^^{ }); // expected-error {{does not have the signature}}
constexpr auto v7 = native_call (^^t7, ^^{ }); // expected-error {{does not have the signature}}
// clang: an uncaught std::meta::exception is the error of the constant
// expression (the initializer of the constexpr variable); its message is a
// note.
constexpr auto v8 = native_call (^^t1, ^^{ a \(x) }); // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{the token sequence is not one piece of source text}}

// The text interface may return tin_result too.
tin_result w1 (const char *);
constexpr auto w = native_call (^^w1, ^^{ }); // expected-error {{no native macro library is loaded}}

// The C header: the layout of std::meta::native_result, version 4 (the
// members of version 2 where they were, invoke_info appended; version 4
// changes the wire format only).
static_assert (sizeof (tin_result) == sizeof (std::meta::native_result));
static_assert (TIN_API_VERSION == 4);
static_assert (offsetof (tin_api, invoke_info)
	       == offsetof (tin_api, depend_on_file) + sizeof (void *));
static_assert (offsetof (tin_api, invoke) == 2 * 4 + 27 * sizeof (void *));
static_assert (TIN_VALUE_LIST == 9);
static_assert (offsetof (tin_api, seq_append_value)
	       == offsetof (tin_api, invoke_info) + 6 * sizeof (void *));
static_assert (sizeof (tin_value) == 16 && offsetof (tin_value, v) == 8);
static_assert (TIN_VALUE_ACCESS == 8 && TIN_ACCESS_CURRENT == 2);
static_assert (offsetof (tin_api, version) == 0);
static_assert (sizeof (tin_handle) == 4);
