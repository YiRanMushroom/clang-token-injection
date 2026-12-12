// recon/spec/behavior.md 3.9, example 5: preprocess(d, tu, place, tokens): macro replacement with the macros of d.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: example 3.
#define SQUARE(x) ((x) * (x))
#define NAME_OF(x) #x
#define FIELD(x) m_##x
constexpr auto here = std::meta::current_preprocessor_context();
constexpr auto defs = macro_definitions_of(here);
#undef SQUARE
// Added, so that the literals of the checks below are not replaced themselves.
#undef NAME_OF
#undef FIELD

using std::meta::tokenize;
constexpr auto tu = translation_unit_of(here);
constexpr auto pl = evaluation_place_of(here);
constexpr auto a = preprocess(defs, tu, pl, tokenize("SQUARE(n + 1)"));    // == ^^{ ((n + 1) * (n + 1)) }
static_assert(a == ^^{ ((n + 1) * (n + 1)) });
constexpr auto b = preprocess(defs, tu, pl, tokenize("NAME_OF(Widget)"));  // == ^^{ "Widget" }
static_assert(b == ^^{ "Widget" });
constexpr auto c = preprocess(defs, tu, pl, tokenize("FIELD(count)"));     // == ^^{ m_count }
static_assert(c == ^^{ m_count });
constexpr auto d = preprocess(defs, tu, pl, tokenize("OTHER(1)"));         // == ^^{ OTHER(1) }: not a macro of defs
static_assert(d == ^^{ OTHER(1) });
// expected-note@*:* {{uncaught exception of type 'std::meta::exception': 'preprocess: unterminated}}
constexpr auto e = preprocess(defs, tu, pl, tokenize("SQUARE(1"));         // expected-error {{constexpr variable 'e' must be initialized by a constant expression}}
constexpr auto f = preprocess({}, tu, pl, tokenize("SQUARE(2)"));          // == ^^{ SQUARE(2) }: no macros
static_assert(f == ^^{ SQUARE(2) });
