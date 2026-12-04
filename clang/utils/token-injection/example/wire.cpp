// Not part of the program: wire types (version 3 of the table), checked by
// the test structured_wire. Compiles iff every check holds.
#include <meta>
#include <string_view>
#include "macros.h"
#include "wire.hpp"

namespace geo3 {
consteval shape grow(shape S) {
  S.n += 1;
  S.name += "!";
  S.v.push_back(S.n);
  S.tags.push_back({S.n, "grown"});
  S.type = ^^long;
  return S;
}
consteval shape identity(shape S) { return S; }
consteval int count_tags(const shape &S) { return S.tags.size(); }
constexpr skew make_skew() { return {1, 2}; }
constexpr int take_skew(skew S) { return S.a; }
constexpr few make_few() { return {1, 2}; }
constexpr int take_few(few F) { return F.a; }
constexpr kinded make_kinded() { return {1, 2}; }
constexpr int take_kinded(kinded K) { return K.a; }
constexpr int twice(int X) { return 2 * X; }
} // namespace geo3

consteval {
  geo3::shape S{"box", 3, ^^int, {1, 2}, {7, "seven"}, {{1, "a"}}, 2.5, true, 9};
  std::meta::queue_injection(std::meta::native_call(
      ^^wire_facts, ^^{ \(std::meta::wire_token(S)) }));
}

using sv = std::string_view;

// Compile time -> native (the value token of std::meta::wire_token(s)).
static_assert(sv(s_name) == "box" && s_n == 3 && s_type_int && s_v == 12);
static_assert(sv(s_tag) == "7:seven" && s_tags == 1 && s_w_x4 == 10 && s_ok &&
              s_u == 9);
// Native -> compile time -> native (invoke by reflection).
static_assert(sv(g_name) == "box!" && g_n == 4 && g_v == 3 &&
              sv(g_last_tag) == "grown" && g_type_long && g_count == 2);
static_assert(e_empty);
// Native -> compile time (a value token in the result).
static_assert(grown().name == "box!" && grown().n == 4 &&
              grown().tags.size() == 2 && grown().type == ^^long);

constexpr bool contains(sv S, sv Part) { return S.find(Part) != sv::npos; }

static_assert(contains(e_check_in, "invoke_info: geo3::take_skew: wire: "
                                   "geo3::skew: check value ") &&
              contains(e_check_in, " does not match ") &&
              contains(e_check_in, "(the element types differ)"));
static_assert(contains(e_check_out, "wire: geo3::skew: check value ") &&
              contains(e_check_out, "(the element types differ)"));
static_assert(sv(e_count_in) ==
              "invoke_info: geo3::take_few: wire: geo3::few: 4 elements "
              "expected (the check value, the name and 2 members), 3 "
              "received");
static_assert(sv(e_count_out) ==
              "wire: few: 3 elements expected (the check value, the name "
              "and 1 members), 4 received");
static_assert(sv(e_kind_in) ==
              "invoke_info: geo3::take_kinded: wire: geo3::kinded: "
              "element 1: a signed integer expected, a string received");
static_assert(sv(e_kind_out) ==
              "wire: kinded: element 1: a string expected, a signed "
              "integer received");
static_assert(contains(e_append, "seq_append_value: wire: geo3::skew: "
                                 "check value "));
static_assert(sv(e_other_type) ==
              "invoke_info: geo3::count_tags: wire: geo3::shape: the "
              "other side sent few, a different entity (the qualified "
              "names differ)");
static_assert(sv(e_not_wire) ==
              "invoke_info: geo3::twice: argument 1: a list needs a "
              "parameter of a wire type (with to_wire, from_wire and "
              "wire_check)");
