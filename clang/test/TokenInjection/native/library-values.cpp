// recon/spec/behavior.md 4.4: extract<T> in native code reads a value of a
// structural type by what the language says about the type: scalars,
// enumerations, arrays, and classes whose bases and members are all public,
// bases then members (std::pair and std::array have no code of their own).
// A type that is not structural (std::optional, std::string) is an error in
// the native code.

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
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile -Xclang -verify bad.cppm -o bad.pcm

//--- gen.cppm
module;
#include <array>
#include <meta>
#include <utility>
export module gen;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

using namespace std::meta::native;

export enum class color : short { red = 3, green = 5 };
export struct base { int b; };
export struct sample : base {
  color c;
  double d;
  int a[3];
};

export namespace gen {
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
  auto [a, n] = extract<std::pair<std::array<int, 2>, int>>(v);
  return a[0] + a[1] + n;
}
@impl double sample_sum(info v) {
  sample s = extract<sample>(v);
  return s.b + int(s.c) + s.d + s.a[0] + s.a[1] + s.a[2];
}
@impl info twice(info v) {
  sample s = extract<sample>(v);
  s.d *= 2;
  return reflect_constant(s);
}
} // namespace gen

//--- main.cpp
// expected-no-diagnostics
#include <array>
#include <meta>
#include <utility>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

enum class color : short { red = 3, green = 5 };
struct base { int b; };
struct sample : base {
  color c;
  double d;
  int a[3];
};

namespace gen {
@nc consteval int pair_diff(std::meta::info);
@nc consteval int array_sum(std::meta::info);
@nc consteval int nested(std::meta::info);
@nc consteval double sample_sum(std::meta::info);
@nc consteval std::meta::info twice(std::meta::info);
} // namespace gen

constexpr std::pair<int, int> p{7, 2};
static_assert(gen::pair_diff(^^p) == 5);
constexpr std::array<int, 3> a{1, 2, 3};
static_assert(gen::array_sum(^^a) == 6);
constexpr std::pair<std::array<int, 2>, int> pa{{1, 2}, 3};
static_assert(gen::nested(^^pa) == 6);
constexpr sample s{{1}, color::green, 0.5, {10, 20, 30}};
static_assert(gen::sample_sum(^^s) == 66.5);
static_assert(std::meta::extract<sample>(gen::twice(^^s)).d == 1.0);
static_assert(std::meta::extract<sample>(gen::twice(^^s)).a[2] == 30);

//--- bad.cppm
module;
#include <meta>
#include <optional>
#include <string>
export module bad;

using namespace std::meta::native;

// expected-error@*:* {{std::meta::native::extract: the type is not a structural type}}
export int optional_of(info v) { return extract<std::optional<int>>(v).value_or(-1); }
// expected-error@*:* {{std::meta::native::extract: the type is not a structural type}}
export std::string string_of(info v) { return extract<std::string>(v); }
// expected-note@*:* 2+ {{in instantiation of}}
// expected-note@*:* 2 {{does not satisfy '__category'}}
// expected-note@*:* 2 {{evaluated to false}}
