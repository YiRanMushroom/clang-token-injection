// preprocessor_definitions lists the definitions in effect in the order they
// stand in the translation unit: predefined macros and those of the command
// line first, then each macro where its #define is read (a macro defined
// again: where the definition in effect is; a header unit's macros where it
// is imported, in the unit's own order). The same in every compile.
// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Wno-experimental-header-units -fmodule-header=user -xc++-user-header h.h -o h.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Wno-experimental-header-units -DFROM_COMMAND_LINE=1 -fmodule-file=h.pcm -fsyntax-only -Xclang -verify main.cpp

//--- h.h
#define UNIT_SECOND 1
#define UNIT_FIRST 2

//--- main.cpp
// expected-no-diagnostics
#include <meta>
#include <string_view>

#define ZETA 1
#define ALPHA 2
import "h.h";
#define MU(x) x
#define BETA 3
#undef ALPHA
#define ALPHA 4
#define OMEGA 5

constexpr auto defs =
    std::meta::macro_definitions_of(std::meta::current_preprocessor_context());

consteval bool in_order() {
  constexpr std::string_view want[] = {
      "__cplusplus", "FROM_COMMAND_LINE", "ZETA", "UNIT_SECOND",
      "UNIT_FIRST",  "MU(x)",             "BETA", "ALPHA",
      "OMEGA"};
  std::size_t k = 0;
  for (auto [n, v] : std::meta::preprocessor_definitions(defs))
    if (k < std::size(want) && n == want[k])
      ++k;
  return k == std::size(want);
}
static_assert(in_order());
