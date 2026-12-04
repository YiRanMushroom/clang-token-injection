// Not part of the program: version 3 of the table (invoke by reflection).
// Compiles iff every check holds.
#include <meta>
#include <string>
#include <string_view>
#include <vector>
#include "macros.h"

namespace lib {
constexpr int square(int X) { return X * X; }
template <class T> constexpr T twice(T X) { return X + X; }
consteval int add_info(std::meta::info V, int B) {
  return std::meta::extract<int>(V) + B;
}
enum class color { red, green };
constexpr color pick(int I) { return I ? color::green : color::red; }
struct pt {
  int x;
  int y;
};
constexpr pt mk(int A) { return {A, -A}; }
constexpr const char *hello() { return "hello"; }
constexpr std::string str(int N) { return std::string(N, 'y'); }
constexpr std::vector<int> ints() { return {1, 2}; }
constexpr int thrower(int X) {
  if (X)
    throw X;
  return 0;
}
consteval int meta_thrower() {
  throw std::meta::exception(u8"no luck", ^^int);
}
int runtime_only(int X) { return X; }
constexpr void nothing() {}
constexpr int g = 3;
constexpr const int &ref_g() { return g; }
struct S {
  static constexpr int st(int X) { return X + 100; }
  constexpr int mem(int X) const { return X; }
};
} // namespace lib

consteval {
  std::meta::queue_injection(std::meta::native_call(
      ^^v3_facts, ^^{ \(^^lib::square) \(^^lib::twice) }));
}

using sv = std::string_view;

static_assert(ex_int == 42 && ex_bool == 1 && ex_char == 'c' &&
              ex_double_x4 == 10);
static_assert(sv(ex_string) == "abc" && ex_info_is_value);
static_assert(sq == 49 && sq_lookup == 64 && sq_same && st == 101);
static_assert(tw == 42 && tw_double_x4 == 10 && tw_short == 18);
static_assert(sq_value == 25 && sq_variable == 9 && tw_value == 12 &&
              add_info == 10);
// The entity token of a value reflection is the value.
static_assert(green_is_value && picked == lib::color::green);
static_assert(made.x == 3 && made.y == -3);
static_assert(ref_is_object && ref_value == 3);
static_assert(sv(hello) == "hello" && sv(str3) == "yyy");
static_assert(void_kind == TIN_VALUE_NONE);

static_assert(sv(e_not_fn) == "invoke_info: lib::pt: 'lib::pt' is not a "
                              "function or function template");
static_assert(sv(e_deduce) == "invoke_info: lib::twice: no overload matches "
                              "these arguments (deduction or conversion "
                              "failed)");
static_assert(sv(e_no_match) == "invoke_info: lib::square: no overload "
                                "matches these arguments (deduction or "
                                "conversion failed)");
static_assert(sv(e_arg) == "invoke_info: lib::square: argument 1: 'int' is "
                           "not a reflection of a value, object, variable or "
                           "enumerator");
static_assert(sv(e_not_constant) == "invoke_info: lib::runtime_only: the call "
                                    "is not a constant expression");
static_assert(sv(e_throw) ==
              "invoke_info: lib::thrower: the function threw an exception");
static_assert(sv(e_meta_throw) == "invoke_info: lib::meta_thrower: no luck");
static_assert(sv(e_not_structural) ==
              "invoke_info: lib::ints: the result type 'std::vector<int>' is "
              "not a structural type: its value cannot be reflected (use "
              "invoke<R> to get it by value)");
static_assert(sv(e_result_kind) == "invoke: the result has another type");
static_assert(sv(e_member) == "invoke_info: lib::S::mem: 'lib::S::mem' is a "
                              "non-static member function");
