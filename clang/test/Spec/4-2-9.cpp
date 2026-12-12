// recon/spec/behavior.md 4.2, example 9: translate_wire<T>. The library
// defines it for std::string_view (read as std::string) and std::span<T>
// (read as std::vector<T>); their wire has only to.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
using namespace std::meta;
template <class T> concept defined = requires { sizeof(T); };
template <class T> concept has_from = requires(const wire_data &d) { wire<T>::from(d); };

static_assert(!defined<translate_wire<int>>);             // not defined: T is not translated
static_assert(!has_from<std::string_view>);               // only to: written as a string is written
static_assert(std::is_same_v<translate_wire<std::string_view>::type, std::string>);
static_assert(!has_from<std::span<int>>);
static_assert(std::is_same_v<translate_wire<std::span<int>>::type, std::vector<int>>);
consteval bool check() {
  return wire<std::string_view>::to("abc").as<std::string>() == "abc" &&
         wire<std::string>::from(wire<std::string_view>::to("abc")) == "abc";
}
static_assert(check());
