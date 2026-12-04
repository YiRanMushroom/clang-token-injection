// Not part of the program: version 2 of the table (std::meta functions by
// name, unique handles, access contexts, lookup). Compiles iff every check
// holds.
#include <meta>
#include <string_view>
#include <type_traits>
#include "macros.h"
class C { public: int a; private: double b = 1.0; };
template <class T, int N> struct S {};
enum E { e1, e2, e3 };
struct B {};
struct D : B {};
namespace geo2 {
struct P {
  int x;
  char c;
};
} // namespace geo2

consteval {
  std::meta::queue_injection(std::meta::native_call(
      ^^v2_facts, ^^{ \(^^C) \(^^S<int, 3>) \(^^E) \(^^D) \(^^geo2::P) }));
}

using sv = std::string_view;

static_assert(n_fields == 2 && first_public && second_private);
static_assert(same_type_handle && same_members);
// At namespace scope current() has no access to C::b; unchecked has.
static_assert(n_unchecked == 2 && n_unprivileged == 1 && n_current == 1);
static_assert(size == sizeof(C));
static_assert(n_targs == 2 && n_enumerators == 3 && n_bases == 1);
static_assert(has_dmi && resubstituted);
static_assert(std::is_same_v<first_type, int>);
static_assert(sv(template_of_error) != "no error");

static_assert(lookup_same && lookup_global && lookup_template);
static_assert(sv(lookup_error) == "invoke: lookup: geo2::nope: 'nope' not found");
static_assert(c_offset_bits == __builtin_offsetof(geo2::P, c) * 8);
// class C is at line 8, column 7.
static_assert(sv(cls_location).ends_with("v2.cpp:8:7"));
