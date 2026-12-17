// Spec 0, 3.3 (review R2 O1): a static_assert message of string literals
// with macro calls among them, in every call form (qualified, a macro
// template, any bracket) and blocks: the strings are joined; it was taken
// for an expression and asserted. Both modes.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
#include <meta>
using seq = std::meta::token_sequence; using namespace std::meta;
consteval seq bstr_impl(seq, seq) { return ^^{ "b" }; }
consteval bstr!(...) = bstr_impl;
namespace N { consteval nstr!(...) = bstr_impl; }
template <int> consteval tstr!(...) = bstr_impl;
static_assert(false, "a" bstr!());                                    // expected-error {{static assertion failed: ab}}
static_assert(false, "a" bstr![]);                                    // expected-error {{static assertion failed: ab}}
static_assert(false, "a" bstr!{} "c");                                // expected-error {{static assertion failed: abc}}
static_assert(false, "a" N::nstr!());                                 // expected-error {{static assertion failed: ab}}
static_assert(false, "a" ::N::nstr!());                               // expected-error {{static assertion failed: ab}}
static_assert(false, "a" tstr<1>!());                                 // expected-error {{static assertion failed: ab}}
static_assert(false, "a" (consteval { queue_injection(^^{ "b" }); })); // expected-error {{static assertion failed: ab}}
static_assert(false, "a" bstr!(x, (y)) "c" bstr![[z]]);               // expected-error {{static assertion failed: abcb}}
