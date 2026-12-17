// Digraphs in token sequences keep their spelling, as in the GCC
// implementation: '<:' is a different token from '[' (equality), and
// display_string_of prints it as written. punctuator_of and symbol_of give
// the primary punctuator. Printed tokens are spaced as GCC spaces them
// (T1-DIGRAPH); the expected texts are GCC's.
//
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -triple x86_64-unknown-linux-gnu -fsyntax-only -verify %s
// expected-no-diagnostics

#include <meta>

using namespace std::meta;

// A value token, as the native interface makes one (\( ) takes no plain
// values since GCC 70a151375c7).
template <class T> consteval token_sequence vt(T v) {
  return token_sequence(__token_tag(), __builtin_ti_token_seq(4, v));
}

consteval bool prints(token_sequence s, const char *text) {
  auto d = display_string_of(s);
  unsigned n = 0;
  while (text[n])
    ++n;
  if (d.size() != n)
    return false;
  for (unsigned i = 0; i != n; ++i)
    if (d[i] != text[i])
      return false;
  return true;
}

// Equality: a digraph equals the token it stands for (R1).
static_assert(^^{ <: :> } == ^^{ [ ] });
static_assert(^^{ <% %> } == ^^{ { } });
static_assert(^^{ <: :> } == ^^{ <::> });
static_assert(^^{ a<:1:> } == tokenize("a <: 1 :>"));
static_assert(tokenize("[") == tokenize("<:"));

// The punctuator is the primary one.
static_assert(punctuator_of((^^{ <: :> })[0]) == punctuator::left_square);
static_assert(punctuator_of((^^{ <% %> })[1]) == punctuator::right_brace);
static_assert(symbol_of(punctuator_of((^^{ <% %> })[0])) == "{");

// Display: the digraph spelling. A digraph is not inert for spacing: a
// number next to it gets a space, as next to other punctuators.
static_assert(prints(^^{ a<:1:> <%x%> }, "a<: 1 :> <%x%>"));
static_assert(prints(^^{ x<:y:> }, "x<:y:>"));
static_assert(prints(^^{ f(<%1, 2%>) }, "f(<% 1, 2 %>)"));
static_assert(prints(^^{ int a<:2:> = <%1%>; }, "int a<: 2 :> = <% 1 %>;"));
static_assert(prints(tokenize("(") + tokenize("<:"), "(<:"));
static_assert(prints(^^{x} + tokenize("<:") + vt(1) + tokenize(":>"),
                     "x<:1:>"));

// Two punctuators that would lex as a digraph are kept apart.
static_assert(prints(^^{<} + ^^{:}, "< :"));
static_assert(prints(^^{<} + ^^{::}, "< ::"));
static_assert(prints(^^{%} + ^^{>}, "% >"));
static_assert(prints(tokenize("<:") + ^^{:}, "<: :"));
static_assert(prints(^^{:} + ^^{>}, ": >"));

// Spacing of other tokens written without a space, as GCC: two punctuators
// or two words get a space, a word and a punctuator none (unless one is a
// numeric literal), never next to a parenthesis, bracket, brace, comma or
// semicolon.
static_assert(prints(^^{+} + ^^{-}, "+ -"));
static_assert(prints(^^{-} + ^^{>}, "- >"));
static_assert(prints(^^{a} + ^^{=} + ^^{b}, "a=b"));
static_assert(prints(^^{1} + ^^{.} + ^^{y}, "1 .y"));
static_assert(prints(^^{a} + ^^{(} + ^^{1} + ^^{)} + ^^{;}, "a(1);"));
static_assert(prints(^^{x} + ^^{\(^^int)}, "x ^^int"));
static_assert(prints(^^{\(^^int)} + ^^{+} + ^^{x}, "^^int+x"));
static_assert(prints(^^{a and(b)}, "a and(b)"));

// Where GCC's spacing would lex as other tokens ('--1', '1.x' as one number,
// '[:' a splice), the text is unspecified: display_string_of is debugging
// output with no re-lex guarantee (user decision 2026-12-02), so either
// spelling is accepted.
static_assert(prints(^^{-} + vt(-1), "--1") ||
              prints(^^{-} + vt(-1), "- -1"));
static_assert(prints(vt(1) + ^^{.x}, "1.x") ||
              prints(vt(1) + ^^{.x}, "1 .x"));
static_assert(prints(tokenize("[") + tokenize(":"), "[:") ||
              prints(tokenize("[") + tokenize(":"), "[ :"));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexperimental-new-constant-interpreter -triple x86_64-unknown-linux-gnu -fsyntax-only -verify %s
