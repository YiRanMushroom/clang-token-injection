// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// Spec 0 (phases 5 and 6, user 2026-12-14): adjacent string literals are
// joined whether written or inserted, as in C: "a" bstr!() is "ab". A macro
// call or a (consteval { }) block after a string is expanded first.
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq b_impl(seq, seq) { return ^^{ "b" }; }
consteval bstr!(...) = b_impl;
consteval seq bc_impl(seq, seq) { return ^^{ "b" "c" }; }
consteval bcstr!(...) = bc_impl;
consteval seq none_impl(seq, seq) { return ^^{ }; }
consteval none!(...) = none_impl;

constexpr std::string_view x = "a" bstr!();
constexpr std::string_view y = bstr!() "c";
constexpr std::string_view z = "a" bstr!() "c";
constexpr std::string_view w = "a" bcstr!() "d";
constexpr std::string_view v = "a" bstr!() bstr!();
constexpr std::string_view e = "a" none!() "c";
constexpr std::string_view p = "a" (consteval { queue_injection(^^{ "b" }); }) "c";
static_assert(x == "ab" && y == "bc" && z == "abc" && w == "abcd" && v == "abb" &&
              e == "ac" && p == "abc");
static_assert(sizeof("a" bstr!()) == 3);

// Where a string literal is not an expression: static_assert's message.
static_assert(true, "a" bstr!());
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
