// recon/spec/behavior.md 1.3, example 1: interpolation of a sequence, a token, a reflection; values are not tokens.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

constexpr seq a = ^^{ }, b = ^^{ };   // for v9 below
consteval seq wrap(seq body) { return ^^{ { \(body) } }; }
static_assert(wrap(^^{ f(); }) == ^^{ { f(); } });           // OK: a sequence is inserted token by token

constexpr int n = 42;
constexpr seq v1 = ^^{ \(n) };                               // expected-error {{}}
constexpr seq v2 = ^^{ \(reflect_constant(n)) };             // OK: one token standing for the constant 42
constexpr seq v3 = ^^{ \("text") };                          // expected-error {{}}
constexpr seq v4 = ^^{ \(str_lit("text")) };                 // OK: == ^^{ "text" }
constexpr seq v5 = ^^{ \(str_lit(L"wide")) };                // OK: == ^^{ L"wide" } (also u"", U"")
constexpr seq v6 = ^^{ \(id("get_", "x", 1)) };              // OK: == ^^{ get_x1 }, one identifier
constexpr seq v7 = ^^{ \(id("1x")) };                        // expected-error {{}}
constexpr seq v8 = ^^{ \(tokenize("a + ", 3, "ull")) };      // OK: == ^^{ a + 3ull }; text is lexed once
constexpr seq v9 = ^^{ \(a, b) };                            // expected-error {{}}
constexpr seq v10 = tokenize("f(", ^^n, ") + 1");             // OK: == ^^{ f(\(^^n)) + 1 }

static_assert(v2.size() == 1);
static_assert(v4 == ^^{ "text" });
static_assert(v5 == ^^{ L"wide" });
static_assert(^^{ \(str_lit(u"u16")) } == ^^{ u"u16" } && ^^{ \(str_lit(U"u32")) } == ^^{ U"u32" });
static_assert(v6 == ^^{ get_x1 } && v6.size() == 1);
static_assert(v8 == ^^{ a + 3ull });
static_assert(v10 == ^^{ f(\(^^n)) + 1 });
