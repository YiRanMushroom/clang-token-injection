// Converted from gcc/testsuite/g++.dg/token-injection/literal-type.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — a token sequence literal is a prvalue of class type std::meta::token_sequence; its elements are std::meta::token
// §4: "we think this merits being a distinct type (from std::meta::info)".

#include <meta>
#include <ranges>
#include <type_traits>

constexpr auto t1 = ^^{ a + b };      // three tokens
static_assert(std::is_same_v<decltype(t1), const std::meta::token_sequence>);
static_assert(std::is_same_v<decltype(^^{ a + b }), std::meta::token_sequence>);
static_assert(std::is_same_v<decltype(^^{ }), std::meta::token_sequence>);

constexpr std::meta::token_sequence t2 = ^^{ int x = 1; };
static_assert(t1 == t1);
static_assert(t1 != t2);

// A class type, a value type, and not a reflection.
static_assert(std::is_class_v<std::meta::token_sequence>);
static_assert(std::is_copy_constructible_v<std::meta::token_sequence>);
static_assert(std::is_copy_assignable_v<std::meta::token_sequence>);
static_assert(!std::is_same_v<std::meta::token_sequence, std::meta::info>);
static_assert(!std::is_convertible_v<std::meta::token_sequence, std::meta::info>);
static_assert(!std::is_convertible_v<std::meta::info, std::meta::token_sequence>);
static_assert(!std::is_constructible_v<std::meta::info, std::meta::token_sequence>);
static_assert(!std::is_constructible_v<std::meta::token_sequence, std::meta::info>);

// §4.1: `using token = /* unspecified scalar type */;`  Here it is a class
// (see IMPLEMENTATION_NOTES.md).
static_assert(std::is_class_v<std::meta::token>);
static_assert(std::is_trivially_copyable_v<std::meta::token>);
static_assert(!std::is_same_v<std::meta::token, std::meta::info>);
static_assert(!std::is_convertible_v<std::meta::token, std::meta::info>);
static_assert(!std::is_convertible_v<std::meta::info, std::meta::token>);
static_assert(!std::is_same_v<std::meta::token, std::meta::token_sequence>);

// Member types and constants listed in §4.1.
static_assert(std::is_same_v<std::meta::token_sequence::value_type, std::meta::token>);
static_assert(std::meta::token_sequence::npos == std::size_t(-1));

// "A token_sequence is a random access range of std::meta::token" (§2).
// §4.1 has begin()/end() return `token const*`; here they return an iterator
// class, so the range is not contiguous (see IMPLEMENTATION_NOTES.md).
static_assert(std::ranges::random_access_range<std::meta::token_sequence>);
static_assert(!std::ranges::contiguous_range<std::meta::token_sequence>);
static_assert(std::ranges::sized_range<std::meta::token_sequence>);
static_assert(std::is_same_v<std::ranges::range_value_t<std::meta::token_sequence>, std::meta::token>);

// The old question "what do <meta> queries do when handed a token sequence"
// (P3294R2, where the literal was an info) no longer arises: such a call does
// not compile.
template <class T>
concept info_query_accepts = requires (T t) { is_type(t); };
static_assert(info_query_accepts<std::meta::info>);
static_assert(!info_query_accepts<std::meta::token_sequence>);
static_assert(!info_query_accepts<std::meta::token>);
