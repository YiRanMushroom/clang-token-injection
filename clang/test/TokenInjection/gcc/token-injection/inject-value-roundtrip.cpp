// Converted from gcc/testsuite/g++.dg/token-injection/inject-value-roundtrip.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — values interpolated with \(e) come back with the same type and value after injection

#include <meta>
#include <string_view>
#include <type_traits>

// DECISION NEEDED: type and value category of a value token
// The paper says only "a token whose meaning is the value of e (not an integer
// literal)".  Assumed: a prvalue of the (cv-unqualified) type of e.
consteval {
  queue_injection(^^{ constexpr auto i = \(42); });
  queue_injection(^^{ constexpr auto neg = \(-7); });
  queue_injection(^^{ constexpr auto big = \(0xFFFF'FFFF'FFFFull); });
  queue_injection(^^{ constexpr auto b = \(true); });
  queue_injection(^^{ constexpr auto c = \('x'); });
  queue_injection(^^{ constexpr auto sum = 1 + \(2) * 3; });
}
static_assert(i == 42 && std::is_same_v<decltype(i), const int>);
static_assert(neg == -7);
static_assert(big == 0xFFFF'FFFF'FFFFull && std::is_same_v<decltype(big), const unsigned long long>);
static_assert(b && std::is_same_v<decltype(b), const bool>);
static_assert(c == 'x' && std::is_same_v<decltype(c), const char>);
static_assert(sum == 7);

// A value token is a single operand, whatever its sign.
consteval { queue_injection(^^{ constexpr int diff = 10 - \(-3); }); }
static_assert(diff == 13);

// Strings.
// DECISION NEEDED: what an interpolated string value is after injection
// The paper interpolates a std::string_view (§2.2, display_string_of) and a
// char const* (§2.3, display_string_of) as values and passes them to functions; it
// does not say whether the token behaves as a string literal (const char[N])
// or as an object of the interpolated type.  Only properties common to both
// are checked.
consteval std::meta::token_sequence str_decl(std::string_view s) {
  return ^^{ constexpr std::string_view sv = \(s); };
}
consteval { queue_injection(str_decl("hello")); }
static_assert(sv == "hello");

// Reflections: the token IS the entity (here a type); no splice is written.
consteval { queue_injection(^^{ constexpr \(^^long) l = 5; }); }
static_assert(std::is_same_v<decltype(l), const long>);
// To get the reflection back, reflect the entity token.
consteval { queue_injection(^^{ constexpr std::meta::info r = ^^\(^^int); }); }
static_assert(r == ^^int);
