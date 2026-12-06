// Converted from gcc/testsuite/g++.dg/token-injection/interp-id-string-literal.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P3294R2 4.6 -- which arguments of \id count as strings.
// The plan only asks for std::string_view; this implementation takes a
// string literal or any class object with size () and data (), like the
// message of a static_assert.

#include <meta>
#include <string>
#include <string_view>

static_assert(^^{ \(std::meta::id(std::string_view("hello"), 1)) } == ^^{ hello1 });
static_assert(^^{ \(std::meta::id("hello", 1)) } == ^^{ hello1 });
static_assert(^^{ \(std::meta::id("he", "llo", 1, "x")) } == ^^{ hello1x });

consteval std::meta::token_sequence f() {
  std::string s = "hello";
  return ^^{ \(std::meta::id(s, s.size())) };
}
static_assert(f() == ^^{ hello5 });

constexpr const char* p = "hello";
// A pointer to the start of a string literal is a string too.
static_assert(^^{ \(std::meta::id(p)) } == ^^{ hello });
// clang: a failed precondition is the error of the constant expression (the
// initializer of the constexpr variable); the reason is a note.
constexpr auto t3 = ^^{ \(std::meta::id(L"hello")) };            // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{only of str_lit}}
static_assert(^^{ \(std::meta::id("a", p)) } == ^^{ ahello });
