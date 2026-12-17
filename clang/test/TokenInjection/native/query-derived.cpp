// recon/spec/behavior.md 4.4: the functions <meta> defines through others
// (types.h, scope.h) are defined the same way on the native side, from the
// queries the compiler answers (native_query.h): native code gets what
// <meta> gives in the program, with its messages.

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
#include <meta>
#include <string>
#include <vector>
export module gen;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

using namespace std::meta::native;

export namespace gen {
// The constructible, assignable and swappable traits of t, as 0/1.
@impl std::string traits(info t) {
  bool v[] = {is_default_constructible_type(t),
              is_copy_constructible_type(t),
              is_move_constructible_type(t),
              is_trivially_default_constructible_type(t),
              is_trivially_copy_constructible_type(t),
              is_trivially_move_constructible_type(t),
              is_nothrow_default_constructible_type(t),
              is_nothrow_copy_constructible_type(t),
              is_nothrow_move_constructible_type(t),
              is_copy_assignable_type(t),
              is_move_assignable_type(t),
              is_trivially_copy_assignable_type(t),
              is_trivially_move_assignable_type(t),
              is_nothrow_copy_assignable_type(t),
              is_nothrow_move_assignable_type(t),
              is_swappable_type(t),
              is_nothrow_swappable_type(t),
              is_swappable_with_type(t, t),
              is_nothrow_swappable_with_type(t, t)};
  std::string s;
  for (bool b : v)
    s += b ? '1' : '0';
  return s;
}
// The invoke traits of f called with a.
@impl std::string invoke(info f, info r, info a) {
  std::vector<info> args{a};
  std::string s;
  s += is_invocable_type(f, args) ? '1' : '0';
  s += is_invocable_r_type(r, f, args) ? '1' : '0';
  s += is_nothrow_invocable_type(f, args) ? '1' : '0';
  s += is_nothrow_invocable_r_type(r, f, args) ? '1' : '0';
  return s;
}
@impl info types(int k, info t, info u, info f) {
  info v[] = {unwrap_reference(t), unwrap_ref_decay(t),
              common_type(std::vector<info>{t, u}),
              common_reference(std::vector<info>{t, u}),
              invoke_result(f, std::vector<info>{u})};
  return v[k];
}
@impl std::size_t sizes(info tup, info var) {
  return tuple_size(tup) * 10 + variant_size(var);
}
@impl info elements(int k, info tup, info var) {
  return k == 0 ? tuple_element(1, tup) : variant_alternative(0, var);
}
// The scope of the call, or <meta>'s message.
@impl info cur_function() { return current_function(); }
@impl info cur_class() { return current_class(); }
@impl info cur_namespace() { return current_namespace(); }
@impl std::string no_function() {
  try {
    current_function();
    return "";
  } catch (const exception &e) {
    return e.what();
  }
}
@impl std::string no_class() {
  try {
    current_class();
    return "";
  } catch (const exception &e) {
    return e.what();
  }
}
} // namespace gen

//--- main.cpp
// expected-no-diagnostics
#include <functional>
#include <meta>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace gen {
@nc consteval std::string traits(std::meta::info);
@nc consteval std::string invoke(std::meta::info, std::meta::info, std::meta::info);
@nc consteval std::meta::info types(int, std::meta::info, std::meta::info,
                                    std::meta::info);
@nc consteval std::size_t sizes(std::meta::info, std::meta::info);
@nc consteval std::meta::info elements(int, std::meta::info, std::meta::info);
@nc consteval std::meta::info cur_function();
@nc consteval std::meta::info cur_class();
@nc consteval std::meta::info cur_namespace();
@nc consteval std::string no_function();
@nc consteval std::string no_class();
} // namespace gen

using namespace std::meta;

consteval std::string traits(info t) {
  bool v[] = {is_default_constructible_type(t),
              is_copy_constructible_type(t),
              is_move_constructible_type(t),
              is_trivially_default_constructible_type(t),
              is_trivially_copy_constructible_type(t),
              is_trivially_move_constructible_type(t),
              is_nothrow_default_constructible_type(t),
              is_nothrow_copy_constructible_type(t),
              is_nothrow_move_constructible_type(t),
              is_copy_assignable_type(t),
              is_move_assignable_type(t),
              is_trivially_copy_assignable_type(t),
              is_trivially_move_assignable_type(t),
              is_nothrow_copy_assignable_type(t),
              is_nothrow_move_assignable_type(t),
              is_swappable_type(t),
              is_nothrow_swappable_type(t),
              is_swappable_with_type(t, t),
              is_nothrow_swappable_with_type(t, t)};
  std::string s;
  for (bool b : v)
    s += b ? '1' : '0';
  return s;
}

struct MoveOnly {
  MoveOnly(MoveOnly &&) = default;
  MoveOnly &operator=(MoveOnly &&) = default;
};
struct Thrower {
  Thrower();
  Thrower(const Thrower &);
};
static_assert(gen::traits(^^int) == traits(^^int));
static_assert(gen::traits(^^MoveOnly) == traits(^^MoveOnly));
static_assert(gen::traits(^^Thrower) == traits(^^Thrower));
static_assert(gen::traits(^^std::string) == traits(^^std::string));
static_assert(gen::traits(^^int &) == traits(^^int &));
// int&& and int&& do not swap: the last two (swappable_with) are false.
static_assert(gen::traits(^^int) == "1111111111111111100");

using F = long (*)(int);
static_assert(gen::invoke(^^F, ^^long, ^^int) ==
              std::string(is_invocable_type(^^F, {^^int}) ? "1" : "0") +
                  (is_invocable_r_type(^^long, ^^F, {^^int}) ? "1" : "0") +
                  (is_nothrow_invocable_type(^^F, {^^int}) ? "1" : "0") +
                  (is_nothrow_invocable_r_type(^^long, ^^F, {^^int}) ? "1" : "0"));
static_assert(gen::invoke(^^F, ^^long, ^^int) == "1100");

using R = std::reference_wrapper<int>;
static_assert(gen::types(0, ^^R, ^^long, ^^F) == unwrap_reference(^^R));
static_assert(gen::types(1, ^^R, ^^long, ^^F) == unwrap_ref_decay(^^R));
static_assert(gen::types(2, ^^R, ^^long, ^^F) == common_type({^^R, ^^long}));
static_assert(gen::types(3, ^^R, ^^long, ^^F) == common_reference({^^R, ^^long}));
static_assert(gen::types(4, ^^R, ^^long, ^^F) == invoke_result(^^F, {^^long}));
static_assert(gen::types(0, ^^R, ^^long, ^^F) == ^^int &);

using T = std::tuple<int, char, double>;
using V = std::variant<short, float>;
static_assert(gen::sizes(^^T, ^^V) == tuple_size(^^T) * 10 + variant_size(^^V));
static_assert(gen::sizes(^^T, ^^V) == 32);
static_assert(gen::elements(0, ^^T, ^^V) == tuple_element(1, ^^T));
static_assert(gen::elements(1, ^^T, ^^V) == variant_alternative(0, ^^V));
static_assert(gen::elements(0, ^^T, ^^V) == ^^char);

namespace ns {
struct S {
  void m() { static_assert(gen::cur_class() == ^^S); }
  static_assert(gen::cur_class() == ^^S);
};
void f() {
  static_assert(gen::cur_function() == ^^f);
  static_assert(gen::cur_namespace() == ^^ns);
}
static_assert(gen::cur_namespace() == ^^ns);
static_assert(gen::no_function() == "current scope does not represent a function");
static_assert(gen::no_class() ==
              "current scope does not represent a class nor a member function");
} // namespace ns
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
