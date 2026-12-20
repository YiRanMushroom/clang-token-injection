// recon/spec/behavior.md 4.4: extract<T> in native code reads a value of a
// structural type by what the language says about the type: scalars,
// enumerations, arrays, and classes whose bases and members are all public,
// bases then members (std::pair and std::array have no code of their own),
// and a type structural through its structural_interface as its r (chapter
// 16: to_structural and from_structural run in the native code; on the
// compiler side as when the value is made a template argument). A type that
// is not structural (std::optional, std::string) is an error in the native
// code.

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
#include <tuple>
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

export class celsius {
  int t_;
public:
  constexpr celsius(int t = 0) : t_(t) {}
  constexpr int tenths() const { return t_; }
};
template <> struct std::meta::structural_interface<celsius> {
  static constexpr int to_structural(const celsius &c) { return c.tenths(); }
  static constexpr celsius from_structural(int r) { return celsius(r); }
};
export struct reading { celsius low, high; int room; };
// No default constructor: an aggregate holding one is built from its parts.
export class kelvin {
  int k_;
public:
  constexpr explicit kelvin(int k) : k_(k) {}
  constexpr int k() const { return k_; }
};
template <> struct std::meta::structural_interface<kelvin> {
  static constexpr int to_structural(const kelvin &v) { return v.k(); }
  static constexpr kelvin from_structural(int r) { return kelvin(r); }
};
export struct span_k : base { kelvin low, high; };

export namespace gen {
@impl long tuple_sum(info v) {
  auto [a, b, c] = extract<std::tuple<int, char, long>>(v);
  return a + b + c;
}
@impl int span_of(info v) {
  reading r = extract<reading>(v);
  return r.high.tenths() - r.low.tenths() + r.room;
}
@impl int kelvin_span(info v) {
  span_k s = extract<span_k>(v);
  return s.high.k() - s.low.k() + s.b;
}
@impl info warmer(info v) {
  return reflect_constant(celsius(extract<celsius>(v).tenths() + 5));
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
#include <tuple>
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

class celsius {
  int t_;
public:
  constexpr celsius(int t = 0) : t_(t) {}
  constexpr int tenths() const { return t_; }
};
template <> struct std::meta::structural_interface<celsius> {
  static constexpr int to_structural(const celsius &c) { return c.tenths(); }
  static constexpr celsius from_structural(int r) { return celsius(r); }
};
struct reading { celsius low, high; int room; };
// No default constructor: an aggregate holding one is built from its parts.
class kelvin {
  int k_;
public:
  constexpr explicit kelvin(int k) : k_(k) {}
  constexpr int k() const { return k_; }
};
template <> struct std::meta::structural_interface<kelvin> {
  static constexpr int to_structural(const kelvin &v) { return v.k(); }
  static constexpr kelvin from_structural(int r) { return kelvin(r); }
};
struct span_k : base { kelvin low, high; };

namespace gen {
@nc consteval int kelvin_span(std::meta::info);
@nc consteval long tuple_sum(std::meta::info);
@nc consteval int span_of(std::meta::info);
@nc consteval std::meta::info warmer(std::meta::info);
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

// Structural through structural_interface: a template argument's value
// (its r recorded), and a variable's (to_structural evaluated once, as for
// X<c>).
constexpr std::tuple<int, char, long> t{1, 2, 3};
static_assert(gen::tuple_sum(^^t) == 6);
static_assert(gen::tuple_sum(std::meta::reflect_constant(t)) == 6);
constexpr reading rd{celsius(180), celsius(215), 3};
static_assert(gen::span_of(^^rd) == 38);
constexpr span_k sk{{1}, kelvin(270), kelvin(300)};
static_assert(gen::kelvin_span(^^sk) == 31);
constexpr celsius c7(7);
static_assert(std::meta::extract<celsius>(gen::warmer(^^c7)).tenths() == 12);
static_assert(std::meta::extract<celsius>(
                  gen::warmer(std::meta::reflect_constant(celsius(1))))
                  .tenths() == 6);

//--- bad.cppm
module;
#include <meta>
#include <optional>
#include <string>
export module bad;

using namespace std::meta::native;

// expected-error@*:* {{static assertion failed: the type is not a structural type}}
export int optional_of(info v) { return extract<std::optional<int>>(v).value_or(-1); }
// expected-error@*:* {{static assertion failed: the type is not a structural type}}
export std::string string_of(info v) { return extract<std::string>(v); }
// expected-note@*:* 2+ {{in instantiation of}}
// expected-note@*:* 2 {{does not satisfy '__structural'}}
// expected-note@*:* 2 {{evaluated to false}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile gen.cppm -o gen.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c gen.pcm -o gen.o
// RUN: %clangxx %{cxx-stdlib} -shared gen.o -o libgen%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=gen.pcm -fnative-macro-lib=./libgen%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile -Xclang -verify bad.cppm -o bad.pcm
