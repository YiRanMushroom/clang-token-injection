// recon/spec/behavior.md 17: gtl::to_string, gtl::cat and
// gtl::literal_value take every arithmetic type the compiler has, not the
// library's list (FIX-GTL-ARITH): __int128 in a strict mode, _Float16,
// __bf16, __float128, _BitInt, and the literals of the extended floating
// types (f16, q) and the bit-precise ones (__wb, __uwb).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -fsyntax-only -std=c++26 -freflection -ftoken-injection -Xclang -verify %s
// expected-no-diagnostics

#include <gtl/text>
#include <gtl/tokens>
#include <meta>

static_assert(gtl::to_string((unsigned __int128)1 << 100) ==
              "1267650600228229401496703205376");
static_assert(gtl::to_string(-((__int128)1 << 90)) ==
              "-1237940039285380274899124224");
static_assert(gtl::to_string((_BitInt(200))1 << 150) ==
              "1427247692705959881058285969449495136382746624");
static_assert(gtl::to_string((_Float16)1.5) == "1.5");
static_assert(gtl::to_string((__bf16)0.25) == "0.25");
static_assert(gtl::to_string((_Float16)-0.0) == "-0");
#ifdef __SIZEOF_FLOAT128__
static_assert(gtl::to_string((__float128)3.25) == "3.25");
static_assert(gtl::to_string(-(__float128)0.5) == "-0.5");
#endif
static_assert(gtl::cat("x", (__int128)-5, "y", (_Float16)2) == "x-5y2");

using B8 = _BitInt(8);
using U3 = unsigned _BitInt(3);
using U1 = unsigned _BitInt(1);

consteval bool literals() {
  using namespace std::meta;
  return gtl::literal_value<int>(tokenize("42")[0]) == 42 &&
         gtl::literal_value<_Float16>(tokenize("1.5f16")[0]) == (_Float16)1.5 &&
         gtl::literal_value<double>(tokenize("1.5f16")[0]) == 1.5 &&
#ifdef __SIZEOF_FLOAT128__
         gtl::literal_value<__float128>(tokenize("1.5q")[0]) == 1.5 &&
         gtl::literal_value<float>(tokenize("0.25Q")[0]) == 0.25f &&
#endif
         gtl::literal_value<unsigned __int128>(tokenize("42ull")[0]) == 42 &&
         gtl::literal_value<long double>(tokenize("2.5L")[0]) == 2.5L &&
         // Bit-precise literals (__wb, __uwb), at their own width.
         type_of(literal_of(tokenize("123__wb")[0])) == dealias(^^B8) &&
         type_of(literal_of(tokenize("5u__wb")[0])) == dealias(^^U3) &&
         type_of(literal_of(tokenize("0x1__WBU")[0])) == dealias(^^U1) &&
         gtl::literal_value<unsigned _BitInt(200)>(tokenize(
             "0x1FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF__uwb")[0]) ==
             ((unsigned _BitInt(200))1 << 193) - 1 &&
         gtl::literal_value<int>(tokenize("5__WB")[0]) == 5;
}
static_assert(literals());
