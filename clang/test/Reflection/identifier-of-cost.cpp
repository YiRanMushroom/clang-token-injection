// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify -fconstexpr-steps=200000 %s
// expected-no-diagnostics
//
// PERF-IDENTIFIER-OF: identifier_of, display_string_of, their UTF-8 forms,
// symbol_of and linkage_name_of make their view with the known length, not
// with char_traits::length over the characters (about 800 evaluation steps
// for a name): 2000 calls on a 200-character name fit in 200000 steps.
#include <meta>
using namespace std::meta;
struct S { int nxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx; int n; };
constexpr info m = nonstatic_data_members_of(^^S, access_context::unchecked())[0];
consteval std::size_t many() {
  std::size_t t = 0;
  for (int i = 0; i != 1000; ++i)
    t += identifier_of(m).size() + display_string_of(m).size();
  return t;
}
static_assert(many() == 1000 * (200 + 203));   // display_string_of: "S::" and the name

// The values are unchanged.
static_assert(identifier_of(^^S::n) == "n" && u8identifier_of(^^S::n) == u8"n");
static_assert(identifier_of(m).size() == 200 && u8identifier_of(m).size() == 200);
static_assert(display_string_of(^^S::n) == "S::n" && u8display_string_of(^^S::n) == u8"S::n");
static_assert(symbol_of(operators::op_less_less_equals) == "<<=" &&
              u8symbol_of(operators::op_less_less_equals) == u8"<<=");
struct \u00e9t\u00e9 { };
static_assert(u8identifier_of(^^\u00e9t\u00e9) == u8"\u00e9t\u00e9" && identifier_of(^^\u00e9t\u00e9).size() == 5);
