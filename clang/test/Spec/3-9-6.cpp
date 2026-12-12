// recon/spec/behavior.md 3.9, example 6: a macro that forwards to preprocess: the macros from where the library saw the header, the translation unit and the place from its own call.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <string>
#include <string_view>
using seq = std::meta::token_sequence;
using namespace std::meta;

#define STR(x) STR_(x)
#define STR_(x) #x
#define WHERE __FILE__ ":" STR(__LINE__)
#define UNIQUE(p) UNIQUE_(p, __COUNTER__)
#define UNIQUE_(p, n) UNIQUE__(p, n)
#define UNIQUE__(p, n) p##n
#line 7 "lib.h"
constexpr auto lib = std::meta::current_preprocessor_context();          // say line 7 of lib.h
#line 100 "main.cpp"

@std::meta::macro
consteval seq where(seq, seq) {
  auto user = std::meta::current_preprocessor_context();                 // the call of where!
  return preprocess(macro_definitions_of(lib), translation_unit_of(user), evaluation_place_of(user), tokenize("WHERE"));
}
@std::meta::macro
consteval seq unique(seq, seq p) {
  auto user = std::meta::current_preprocessor_context();
  return preprocess(macro_definitions_of(lib), translation_unit_of(user), evaluation_place_of(user),
                    tokenize("UNIQUE") + ^^{ (\(p)) });
}

// Added: whether namespace ns has an int variable named v<n>.
consteval bool has_v(info ns, int n) {
  for (info m : members_of(ns, access_context::unchecked()))
    if (is_variable(m) && has_identifier(m) && identifier_of(m) == "v" + std::to_string(n))
      return type_of(m) == ^^int;
  return false;
}

// Changed for the check: w is constexpr; #line puts it on line 20 of main.cpp.
#line 20 "main.cpp"
constexpr const char *w = where!();            // "main.cpp" ":" "20" when written on line 20 of main.cpp
static_assert(std::string_view(w) == "main.cpp" ":" "20");
// Added: the value of the counter before the three lines, and a namespace
// around them so that the names they declare can be looked at.
constexpr int base = __COUNTER__;
namespace uq {
int UNIQUE(v);                       // v0, say
int unique!(v);                      // v1: the same counter
int UNIQUE(v);                       // v2
}
static_assert(has_v(^^uq, base + 1) && has_v(^^uq, base + 2) && has_v(^^uq, base + 3));
static_assert(!has_v(^^uq, base) && !has_v(^^uq, base + 4));
static_assert(__COUNTER__ == base + 4);
constexpr auto x = preprocess(macro_definitions_of(lib), translation_unit_of(lib), evaluation_place_of(lib), tokenize("WHERE"));
                                     // "lib.h" ":" "7": the place of lib
static_assert(x == ^^{ "lib.h" ":" "7" });
