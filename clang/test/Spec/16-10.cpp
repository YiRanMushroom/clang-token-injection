// recon/spec/behavior.md 16, examples 10 and 11: what the library provides:
// basic_string_view and span<const T> by contents, tuple by its elements.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

#include <meta>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>

template <std::string_view S> struct Name {
  static constexpr std::size_t len = S.size();
};

static_assert(Name<"abc">::len == 3);                      // OK: a string literal may be the argument
static_assert(Name<std::string("abc")>::len == 3);         // OK: converted to string_view, contents copied
                                                           // in the same evaluation; the temporary may then go
static_assert(std::is_same_v<Name<"abc">, Name<std::string_view("abcd", 3)>>);   // same contents
static_assert(std::is_same_v<Name<"abc">, Name<std::string("abc")>>);

constexpr int a3[] = {1, 2, 3};
template <std::span<const int> S> struct Sum { static constexpr int v = S[0] + S[1] + S[2]; };
static_assert(Sum<a3>::v == 6);                            // OK

template <std::tuple<int, std::string_view> T> struct Field {};
using namespace std::literals;
static_assert(std::is_same_v<Field<std::tuple(1, "x"sv)>, Field<std::tuple(1, std::string_view("xy", 1))>>);

// Inside Name<"abc">, S.data() points to the static copy, not to the literal.
template <std::string_view S> constexpr const char *data_of = S.data();
static_assert(data_of<"abc"> == data_of<std::string("abc")>);
static_assert(!std::is_string_literal(data_of<"abc">));
