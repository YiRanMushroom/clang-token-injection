// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// expected-no-diagnostics

// An __int128 or _BitInt converted to bool is true unless it is zero, also
// when its lowest bit is 0 (the bytecode interpreter took only that bit).
using u128 = unsigned __int128;
static_assert((bool)(u128(1) << 20));
static_assert((bool)(u128(1) << 64));
static_assert((bool)(__int128(-2)));
static_assert(!(bool)u128(0));
constexpr u128 V = 0x14000000000000ULL;
static_assert(V);
static_assert(!!V);
constexpr bool test(u128 X) {
  if (X)
    return true;
  return false;
}
static_assert(test(V));
static_assert((bool)(_BitInt(100))(1LL << 40));
static_assert(!(bool)(unsigned _BitInt(70))0);
