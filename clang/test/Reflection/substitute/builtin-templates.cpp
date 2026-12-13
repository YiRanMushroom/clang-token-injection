// The builtin templates (__make_integer_seq, __type_pack_element) are members
// of the global namespace: substitute gives the type they make.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

#include <meta>
#include <utility>

consteval std::meta::info builtin(std::string_view name) {
  for (auto m : std::meta::members_of(^^::, std::meta::access_context::unchecked()))
    if (std::meta::is_template(m) && std::meta::identifier_of(m) == name)
      return m;
  return {};
}
constexpr auto mis = builtin("__make_integer_seq");
static_assert(std::meta::substitute(mis, {^^std::integer_sequence, ^^int,
                                          std::meta::reflect_constant(3)}) ==
              ^^std::integer_sequence<int, 0, 1, 2>);
constexpr auto tpe = builtin("__type_pack_element");
static_assert(std::meta::substitute(tpe, {std::meta::reflect_constant(1uz),
                                          ^^char, ^^long}) == ^^long);
static_assert(!std::meta::can_substitute(
    tpe, {std::meta::reflect_constant(5uz), ^^char}));
