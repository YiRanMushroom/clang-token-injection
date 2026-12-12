// recon/spec/behavior.md 3.9, example 7: a macro name in a ^^{ } literal is replaced where the literal is written; tokenize gives the name itself, to be replaced by preprocess.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <string_view>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: example 3.
#define SQUARE(x) ((x) * (x))
#define NAME_OF(x) #x
#define FIELD(x) m_##x
constexpr auto here = std::meta::current_preprocessor_context();
constexpr auto defs = macro_definitions_of(here);
#undef SQUARE

@std::meta::macro
consteval seq name_of(seq, seq x) {
  // return ^^{ NAME_OF(\(x)) };                                   // would be the string "\(x)"
  auto user = std::meta::current_preprocessor_context();
  return preprocess(defs, translation_unit_of(user), evaluation_place_of(user),
                    tokenize("NAME_OF") + ^^{ (\(x)) });           // the string of the argument
}
static_assert(std::string_view(name_of!(Widget)) == "Widget");     // OK

// Added: the line that is a comment above, in a function of its own.
consteval seq name_of_literal(seq, seq x) {
  return ^^{ NAME_OF(\(x)) };                                      // would be the string "\(x)"
}
static_assert(name_of_literal(^^{ }, ^^{ Widget }) == tokenize(R"t("\(x)")t"));
