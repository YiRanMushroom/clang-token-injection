// recon/spec/behavior.md 3.9, example 10: gtl::import_macro: the tokens of a macro name! that forwards to preprocess; a macro not among the definitions is an error.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <gtl/preprocessor>
#include <meta>
#include <string>
#include <string_view>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: the macros and the context lib of example 6.
#define STR(x) STR_(x)
#define STR_(x) #x
#define WHERE __FILE__ ":" STR(__LINE__)
#define UNIQUE(p) UNIQUE_(p, __COUNTER__)
#define UNIQUE_(p, n) UNIQUE__(p, n)
#define UNIQUE__(p, n) p##n
constexpr auto lib = std::meta::current_preprocessor_context();

consteval {
  queue_injection(gtl::import_macro(macro_definitions_of(lib), "WHERE", "where2"));
  queue_injection(gtl::import_macro(macro_definitions_of(lib), "UNIQUE", "unique2"));
}
consteval { queue_injection(gtl::import_macro(macro_definitions_of(lib), "NO_SUCH", "x")); }   // expected-error {{cannot import macro 'NO_SUCH': the macro definitions have no such macro}}

// Added: whether namespace ns has an int variable named v<n>.
consteval bool has_v(info ns, int n) {
  for (info m : members_of(ns, access_context::unchecked()))
    if (is_variable(m) && has_identifier(m) && identifier_of(m) == "v" + std::to_string(n))
      return type_of(m) == ^^int;
  return false;
}

// Changed for the check: w2 is constexpr; #line puts it on line 20 of main.cpp.
#line 20 "main.cpp"
constexpr const char *w2 = where2!();          // as where!() above
static_assert(std::string_view(w2) == "main.cpp" ":" "20");
// Added: the value of the counter before, and a namespace around the line.
constexpr int base = __COUNTER__;
namespace uq {
int unique2!(v);                     // as unique!(v) above
}
static_assert(has_v(^^uq, base + 1));
static_assert(__COUNTER__ == base + 2);
