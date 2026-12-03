// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// extract of every primitive result type: the bytecode interpreter pushes a
// metafunction result by its primitive type (was: floating results failed;
// metalib misc_test.cpp:55, GCC fork accepts).

#include <meta>

struct [[=1, =2.5]] A {};
consteval double d0() {
  return std::meta::extract<double>(std::meta::annotations_of(^^A)[1]);
}
static_assert(d0() == 2.5);
constexpr double v = std::meta::extract<double>(std::meta::reflect_constant(2.5));
static_assert(v == 2.5);
static_assert(std::meta::extract<float>(std::meta::reflect_constant(1.5f)) == 1.5f);
static_assert(std::meta::extract<long double>(std::meta::reflect_constant(0.25L)) == 0.25L);
static_assert(std::meta::extract<bool>(std::meta::reflect_constant(true)));
static_assert(std::meta::extract<char>(std::meta::reflect_constant(char(7))) == 7);
static_assert(std::meta::extract<unsigned long long>(std::meta::reflect_constant(~0ULL)) == ~0ULL);
static_assert(std::meta::extract<__int128>(std::meta::reflect_constant(__int128(1) << 100)) == (__int128(1) << 100));
