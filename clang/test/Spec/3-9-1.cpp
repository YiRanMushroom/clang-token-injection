// recon/spec/behavior.md 3.9, example 1: the functions of std::meta for preprocessor contexts, as declared.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>
using seq = std::meta::token_sequence;
using namespace std::meta;

// The block as written: it declares again what <meta> declares, so it is
// accepted only if nothing differs in a return type.
namespace std::meta {
  consteval info current_preprocessor_context();          // the context of this point
  consteval info macro_definitions_of(info context);      // the preprocessor macros defined at the point
  consteval info translation_unit_of(info context);       // the translation unit of the point: its __COUNTER__
  consteval info evaluation_place_of(info context);       // the file and line of the point

  consteval std::vector<std::pair<std::string_view, std::string_view>>
    preprocessor_definitions(info definitions);
  consteval token_sequence preprocess(info definitions, info translation_unit, info place, token_sequence);
}

// Added: each name is one function of exactly the declared type (a second
// overload would make the address ambiguous).
static_assert(std::is_same_v<decltype(&std::meta::current_preprocessor_context), info (*)()>);
static_assert(std::is_same_v<decltype(&std::meta::macro_definitions_of), info (*)(info)>);
static_assert(std::is_same_v<decltype(&std::meta::translation_unit_of), info (*)(info)>);
static_assert(std::is_same_v<decltype(&std::meta::evaluation_place_of), info (*)(info)>);
static_assert(std::is_same_v<decltype(&std::meta::preprocessor_definitions),
              std::vector<std::pair<std::string_view, std::string_view>> (*)(info)>);
static_assert(std::is_same_v<decltype(&std::meta::preprocess),
              token_sequence (*)(info, info, info, token_sequence)>);
// Added: they are defined (callable in a constant expression).
constexpr info ctx = current_preprocessor_context();
static_assert(preprocess(macro_definitions_of(ctx), translation_unit_of(ctx), evaluation_place_of(ctx),
                         ^^{ a }) == ^^{ a });
static_assert(!preprocessor_definitions(macro_definitions_of(ctx)).empty());
