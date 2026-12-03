// Converted from gcc/testsuite/g++.dg/token-injection/token-identifier-of.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — identifier_of(token) returns the spelling of an identifier token as a string_view

#include <algorithm>
#include <meta>
#include <optional>
#include <string_view>
#include <type_traits>

using std::meta::token;
using std::meta::token_sequence;

// consteval auto identifier_of(token tok) -> string_view;  // must be an identifier
static_assert(std::is_same_v<decltype(identifier_of((^^{ a })[0])), std::string_view>);

static_assert(identifier_of((^^{ hello })[0]) == "hello");
static_assert(identifier_of((^^{ std::vector })[2]) == "vector");
static_assert(identifier_of((^^{ _1 })[0]) == "_1");
static_assert(identifier_of((^^{ final })[0]) == "final");
static_assert(identifier_of(std::meta::id("get_", "x", 1)) == "get_x1");
static_assert(identifier_of(std::meta::tokenize("made_up")[0]) == "made_up");

// It is an overload next to the P2996 identifier_of(info); both are usable
// in one expression.
struct S { int member; };
static_assert(identifier_of(^^S::member) == identifier_of((^^{ member })[0]));
static_assert(identifier_of(std::meta::id(identifier_of(^^S::member))) == "member");

// The result outlives the sequence it was read from.
consteval std::string_view first_name() {
  auto tmp = ^^{ temporary + 1 };
  return identifier_of(tmp[0]);
}
static_assert(first_name() == "temporary");

// The §3.4 use: find the largest _N placeholder to get an arity.
consteval auto placeholder_index(std::string_view id) -> std::optional<int> {
  if (id.size() == 2 and id[0] == '_' and '1' <= id[1] and id[1] <= '9') {
    return id[1] - '0';
  }
  return std::nullopt;
}
consteval int arity_of(token_sequence body) {
  auto arity = std::optional<int>();
  for (std::meta::token tok : body) {
    if (token_kind_of(tok) == std::meta::token_kind::identifier) {
      arity = std::max(arity, placeholder_index(identifier_of(tok)));
    }
  }
  return arity.value_or(0);
}
static_assert(arity_of(^^{ _1.y < _2.y }) == 2);
static_assert(arity_of(^^{ _3 }) == 3);
static_assert(arity_of(^^{ x + 1 }) == 0);
static_assert(arity_of(^^{ "_9" }) == 0);       // inside a string literal: not an identifier

// The §3.13 use: the first token of `sometimes(y)` names a member.
consteval bool names_member(token_sequence init, std::meta::info cls) {
  std::string_view name = identifier_of(init[0]);
  for (std::meta::info m : nonstatic_data_members_of(cls, std::meta::access_context::unchecked())) {
    if (has_identifier(m) && identifier_of(m) == name) return true;
  }
  return false;
}
static_assert(names_member(^^{ member(y) }, ^^S));
static_assert(!names_member(^^{ sometimes(y) }, ^^S));

// Wrong-kind arguments are in m2/token-queries-neg.C.
