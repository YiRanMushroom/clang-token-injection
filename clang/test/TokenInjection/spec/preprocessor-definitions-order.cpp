// preprocessor_definitions lists the definitions in effect in the order they
// stand in the translation unit: predefined macros and those of the command
// line first, then each macro where its #define is read (a macro defined
// again: where the definition in effect is). The same in every compile.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -DFROM_COMMAND_LINE=1 -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

#include <meta>
#include <string_view>

#define ZETA 1
#define ALPHA 2
#define MU(x) x
#define BETA 3
#undef ALPHA
#define ALPHA 4
#define OMEGA 5

constexpr auto defs =
    std::meta::macro_definitions_of(std::meta::current_preprocessor_context());

consteval bool in_order() {
  constexpr std::string_view want[] = {"__cplusplus", "FROM_COMMAND_LINE",
                                       "ZETA",        "MU(x)",
                                       "BETA",        "ALPHA",
                                       "OMEGA"};
  std::size_t k = 0;
  for (auto [n, v] : std::meta::preprocessor_definitions(defs))
    if (k < std::size(want) && n == want[k])
      ++k;
  return k == std::size(want);
}
static_assert(in_order());
