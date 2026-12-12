// recon/spec/behavior.md 3.9, example 4: preprocessor_definitions(d): one pair for each macro; the definitions are those of the point the context was taken at.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <string>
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

consteval bool defines(std::meta::info d, std::string_view name) {
  for (auto [n, v] : preprocessor_definitions(d))
    if (n == name || n.starts_with(std::string(name) + "(")) return true;
  return false;
}
static_assert(defines(defs, "SQUARE"));              // OK: taken before the #undef
static_assert(!defines(macro_definitions_of(std::meta::current_preprocessor_context()), "SQUARE"));
static_assert(preprocessor_definitions(std::meta::info{}).empty());
