// recon/spec/behavior.md 4.4: extract<T> in native code of a value of a
// standard library class. pair and std::array are encoded by the compiler
// from their members; optional, expected, tuple and string through the
// library wire<T>::to, which uses only their public interface: the same for
// every standard library.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile gen.cppm -o gen.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c gen.pcm -o gen.o
// RUN: %clangxx %{cxx-stdlib} -shared gen.o -o libgen%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=gen.pcm -fnative-macro-lib=./libgen%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp

//--- gen.cppm
module;
#include <array>
#include <expected>
#include <meta>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
export module gen;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

using namespace std::meta::native;

export namespace gen {
@impl int optional_of(info v) {
  return extract<std::optional<int>>(v).value_or(-1);
}
@impl int expected_of(info v) {
  std::expected<int, short> e = extract<std::expected<int, short>>(v);
  return e ? *e : -e.error();
}
@impl std::string string_of(info v) { return extract<std::string>(v); }
@impl long tuple_sum(info v) {
  auto [a, b, c] = extract<std::tuple<int, char, long>>(v);
  return a + b + c;
}
@impl int pair_diff(info v) {
  auto [a, b] = extract<std::pair<int, int>>(v);
  return a - b;
}
@impl int array_sum(info v) {
  int n = 0;
  for (int x : extract<std::array<int, 3>>(v))
    n += x;
  return n;
}
@impl int nested(info v) {
  auto [a, o] = extract<std::pair<std::array<int, 2>, std::optional<int>>>(v);
  return a[0] + a[1] + o.value_or(100);
}
} // namespace gen

//--- main.cpp
// expected-no-diagnostics
#include <array>
#include <expected>
#include <meta>
#include <optional>
#include <string>
#include <tuple>
#include <utility>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace gen {
@nc consteval int optional_of(std::meta::info);
@nc consteval int expected_of(std::meta::info);
@nc consteval std::string string_of(std::meta::info);
@nc consteval long tuple_sum(std::meta::info);
@nc consteval int pair_diff(std::meta::info);
@nc consteval int array_sum(std::meta::info);
@nc consteval int nested(std::meta::info);
} // namespace gen

constexpr std::optional<int> nine{9};
constexpr std::optional<int> none;
static_assert(gen::optional_of(^^nine) == 9);
static_assert(gen::optional_of(^^none) == -1);

constexpr std::expected<int, short> good{4};
constexpr std::expected<int, short> bad{std::unexpect, short(3)};
static_assert(gen::expected_of(^^good) == 4);
static_assert(gen::expected_of(^^bad) == -3);

constexpr std::string short_text = "abc";
static_assert(gen::string_of(^^short_text) == "abc");

constexpr std::tuple<int, char, long> t{1, 2, 3};
static_assert(gen::tuple_sum(^^t) == 6);
constexpr std::pair<int, int> p{7, 2};
static_assert(gen::pair_diff(^^p) == 5);
constexpr std::array<int, 3> a{1, 2, 3};
static_assert(gen::array_sum(^^a) == 6);
constexpr std::pair<std::array<int, 2>, std::optional<int>> pa{{1, 2}, 3};
static_assert(gen::nested(^^pa) == 6);
