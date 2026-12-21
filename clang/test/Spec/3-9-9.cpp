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
//                                                      std::string_view name, import_options options = {});
//   }
// It is not written again here (a default argument cannot be given twice).
// Checked: the function has exactly this type, takes these arguments with
// and without the options, and returns a token sequence.
static_assert(std::is_same_v<decltype(&gtl::import_macro),
                             std::meta::token_sequence (*)(std::meta::info, std::string_view, std::string_view,
                                                           gtl::import_options)>);
#define ONE 1
constexpr info defs = macro_definitions_of(current_preprocessor_context());
static_assert(std::is_same_v<decltype(gtl::import_macro(std::meta::info{}, std::string_view{}, std::string_view{})),
                             std::meta::token_sequence>);
static_assert(std::is_same_v<decltype(gtl::import_macro(std::meta::info{}, std::string_view{}, std::string_view{}, {.exported = true})),
                             std::meta::token_sequence>);
static_assert(!gtl::import_macro(defs, "ONE", "one").empty());
static_assert(gtl::import_macro(defs, "ONE", "one") == gtl::import_macro(defs, "ONE", "one", {}));
static_assert(gtl::import_macro(defs, "ONE", "one") != gtl::import_macro(defs, "ONE", "one", {.exported = true}));
// The options are import_options; a bool is not one.
template <class O>
concept options_of = requires(O o) { gtl::import_macro(defs, "ONE", "one", o); };
static_assert(options_of<gtl::import_options> && !options_of<bool>);
