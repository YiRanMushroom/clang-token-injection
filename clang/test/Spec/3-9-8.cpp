// recon/spec/behavior.md 3.9, example 8: preprocess carries out no pragma: _Pragma stays a token and acts where the tokens are injected; a pragma that changes the preprocessor's macros is an error there.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

#define QUIET(x) _Pragma("clang diagnostic push") x _Pragma("clang diagnostic pop")
#define SAVE _Pragma("push_macro(\"N\")")
constexpr auto pp2 = std::meta::current_preprocessor_context();
constexpr auto q = preprocess(macro_definitions_of(pp2), translation_unit_of(pp2), evaluation_place_of(pp2),
                              tokenize("QUIET(int v;)"));        // OK: `push`, `int v;`, `pop`, still as tokens
static_assert(q == tokenize("_Pragma(\"clang diagnostic push\") int v; _Pragma(\"clang diagnostic pop\")"));
consteval { queue_injection(q); }                                // OK: the pragmas act here, around `int v;`
static_assert(__is_same(decltype(v), int));
constexpr auto r = preprocess(macro_definitions_of(pp2), translation_unit_of(pp2), evaluation_place_of(pp2), tokenize("SAVE"));
                                                                 // OK so far: the pragma is only a token
static_assert(r == tokenize("_Pragma(\"push_macro(\\\"N\\\")\")"));
consteval { queue_injection(r); }                                // expected-error {{'#pragma push_macro' cannot be injected: it would change the preprocessor's macros}}
