// Converted from gcc/testsuite/g++.dg/token-injection/template-literal-in-template.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — token sequence literals written inside templates
// The contents of a literal are only lexed, so nothing in them is dependent;
// only interpolated expressions see template parameters.

#include <concepts>
#include <meta>
#include <string_view>

// A literal in a template has the same type as anywhere else.
template <class T>
consteval auto plain() { return ^^{ T t = T(); }; }
static_assert(std::same_as<decltype(plain<int>()), std::meta::token_sequence>);
static_assert(plain<int>() == plain<long>());           // `T` is just an identifier
static_assert(plain<int>() == ^^{ T t = T(); });
static_assert(plain<int>().size() == 7);

// Template parameters reach the tokens only through interpolation.
template <class T, int N>
consteval auto decl() { return ^^{ \(^^T) arr[\(std::meta::reflect_constant(N))]; }; }
static_assert(decl<int, 3>() == decl<int, 3>());
static_assert(decl<int, 3>() != decl<long, 3>());
static_assert(decl<int, 3>() != decl<int, 4>());
static_assert(decl<int, 3>().size() == 6);              // type, arr, [, value, ], ;

// A variable template whose value is a token sequence.
template <class T>
constexpr auto member_decl = ^^{ \(^^T) value; };
static_assert(member_decl<int> == member_decl<int>);
static_assert(member_decl<int> != member_decl<char>);

// Pack expansion inside an interpolation (§2: `\(e...)`, comma-delimited).
template <class... Ts>
consteval auto type_list() { return ^^{ \(^^Ts...) }; }
static_assert(type_list<>() == ^^{ });
static_assert(type_list<int>() == ^^{ \(^^int) });
static_assert(type_list<int, char>() == ^^{ \(^^int), \(^^char) });
static_assert(type_list<int, char, long>().size() == 5);

template <class... Ts>
consteval auto count_tokens() { return ^^{ \(std::meta::reflect_constant(sizeof...(Ts))) }; }
static_assert(count_tokens<int, int>() == count_tokens<char, long>());

// A literal in a template that is never instantiated is never looked at beyond lexing.
template <class T>
consteval auto garbage() { return ^^{ ) ] this is not C++ \(T::no_such_member) ( [ }; }

// A literal in a member of a class template; injection from a function template.
template <class T>
struct Maker {
  static consteval auto var(std::string_view name) {
    return ^^{ inline constexpr \(^^T) \(std::meta::id(name)) = \(std::meta::reflect_constant(static_cast<int>(sizeof(T)))); };
  }
};
template <class T>
consteval void add_var(std::string_view name) { queue_injection(Maker<T>::var(name)); }

consteval {
  add_var<char>("size_c");
  add_var<long>("size_l");
}
static_assert(size_c == 1 && size_l == sizeof(long));
static_assert(std::same_as<decltype(size_c), const char>);
