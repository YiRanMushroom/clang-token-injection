// recon/spec/behavior.md 3.9, example 9: gtl::import_macro, as declared.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <gtl/preprocessor>
#include <meta>
#include <string_view>
#include <type_traits>
using seq = std::meta::token_sequence;
using namespace std::meta;

// The block declares:
//   namespace gtl {
//     consteval std::meta::token_sequence import_macro(std::meta::info definitions, std::string_view macro,
//                                                      std::string_view name, bool exported = false);
//   }
// It is not written again here (a default argument cannot be given twice).
// Checked: the function has exactly this type, takes these arguments with
// and without `exported`, and returns a token sequence.
static_assert(std::is_same_v<decltype(&gtl::import_macro),
                             std::meta::token_sequence (*)(std::meta::info, std::string_view, std::string_view, bool)>);
#define ONE 1
constexpr info defs = macro_definitions_of(current_preprocessor_context());
static_assert(std::is_same_v<decltype(gtl::import_macro(std::meta::info{}, std::string_view{}, std::string_view{})),
                             std::meta::token_sequence>);
static_assert(std::is_same_v<decltype(gtl::import_macro(std::meta::info{}, std::string_view{}, std::string_view{}, true)),
                             std::meta::token_sequence>);
static_assert(!gtl::import_macro(defs, "ONE", "one").empty());
static_assert(gtl::import_macro(defs, "ONE", "one") == gtl::import_macro(defs, "ONE", "one", false));
static_assert(gtl::import_macro(defs, "ONE", "one") != gtl::import_macro(defs, "ONE", "one", true));
