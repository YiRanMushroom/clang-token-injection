// Converted from gcc/testsuite/g++.dg/token-injection/inject-value-roundtrip.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Values inserted with \(std::meta::reflect_constant(v)) come back with the
// same type and value after injection: the token is the splice of the
// reflection of a constant (IMPLEMENTATION_NOTES "Interpolation takes no
// plain values", "Interpolated reflections parse as a splice").

#include <meta>
#include <string_view>
#include <type_traits>

using std::meta::reflect_constant;

consteval {
  queue_injection(^^{ constexpr auto i = \(reflect_constant(42)); });
  queue_injection(^^{ constexpr auto neg = \(reflect_constant(-7)); });
  queue_injection(^^{ constexpr auto big = \(reflect_constant(0xFFFF'FFFF'FFFFull)); });
  queue_injection(^^{ constexpr auto b = \(reflect_constant(true)); });
  queue_injection(^^{ constexpr auto c = \(reflect_constant('x')); });
  queue_injection(^^{ constexpr auto sum = 1 + \(reflect_constant(2)) * 3; });
}
static_assert(i == 42 && std::is_same_v<decltype(i), const int>);
static_assert(neg == -7);
static_assert(big == 0xFFFF'FFFF'FFFFull && std::is_same_v<decltype(big), const unsigned long long>);
static_assert(b && std::is_same_v<decltype(b), const bool>);
static_assert(c == 'x' && std::is_same_v<decltype(c), const char>);
static_assert(sum == 7);

// One operand, whatever its sign.
consteval { queue_injection(^^{ constexpr int diff = 10 - \(reflect_constant(-3)); }); }
static_assert(diff == 13);

// Strings: a string literal token (str_lit), or the string literal object
// of reflect_constant_string.
consteval std::meta::token_sequence str_decl(std::string_view s) {
  return ^^{ constexpr std::string_view sv = \(std::meta::str_lit(s));
	     constexpr std::string_view sv2 = \(std::meta::reflect_constant_string(s)); };
}
consteval { queue_injection(str_decl("hello")); }
static_assert(sv == "hello" && sv2 == "hello");

// Reflections: the token is the splice of the entity (here typename [: r :]).
consteval { queue_injection(^^{ constexpr \(^^long) l = 5; }); }
static_assert(std::is_same_v<decltype(l), const long>);
// The reflection itself is the reflection of a constant reflection.
consteval { queue_injection(^^{ constexpr std::meta::info r = \(reflect_constant(^^int)); }); }
static_assert(r == ^^int);
// ^^\(r) is ^^[: r :]: valid for a type (^^typename [: r :]).
consteval { queue_injection(^^{ constexpr std::meta::info r2 = ^^\(^^int); }); }
static_assert(r2 == ^^int);
