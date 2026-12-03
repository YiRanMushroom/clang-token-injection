// Converted from gcc/testsuite/g++.dg/token-injection/clone-template-argument-list-for.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.9 — template_argument_list_for(d): the clone's template parameter names as an argument list; refused for a non-terminal pack
// §4.1: -> token_sequence, `T0, T1, T2...` (refused: nonterminal pack).

#include <cstddef>
#include <meta>
#include <type_traits>

template <class T> struct Unary { };
template <class A, std::size_t N, class... Rest> struct Variadic { };

consteval bool as_documented() {
  using namespace std::meta;
  return template_argument_list_for(declaration_of(^^Unary)) == ^^{ T0 }
      && template_argument_list_for(declaration_of(^^Variadic)) == ^^{ T0, T1, T2... }
      && template_argument_list_for(
           declaration_of(^^Variadic, {.template_parameter_prefix = "Arg"}))
         == ^^{ Arg0, Arg1, Arg2... };
}
static_assert(as_documented());

// §2.9: `auto self = ^^{ \(tmpl)<\(args)> };` names "the template applied to
// its own parameters" inside a head built from the same clone.
template <class T> constexpr bool is_marked = false;
consteval void mark(std::meta::info tmpl) {
  using namespace std::meta;
  auto d = declaration_of(tmpl);
  auto self = ^^{ \(tmpl)<\(template_argument_list_for(d))> };
  queue_injection(^^::, ^^{
    template <\(template_parameter_list_for(d, {.defaults = false}))>
    constexpr bool is_marked<\(self)> = true;
  });
}
consteval { mark(^^Unary); mark(^^Variadic); }
static_assert(is_marked<Unary<int>>);
static_assert(is_marked<Variadic<int, 0>>);
static_assert(is_marked<Variadic<int, 1, char, char>>);
static_assert(!is_marked<int>);

// A function template whose pack is not last (deducible, so it is a valid
// declaration): an argument list `T0..., T1` cannot name its specializations.
template <class... Ts, class U> void nonterminal(Ts..., U);

// DECIDED: the paper says "refused" without saying how; it is an error at the
// call.
constexpr auto refused = std::meta::template_argument_list_for(std::meta::declaration_of(^^nonterminal));   // expected-error {{}}

// template_parameter_list_for has no such restriction.
static_assert(!std::meta::template_parameter_list_for(std::meta::declaration_of(^^nonterminal)).empty());

// The lists of two clones of the same template with the same naming are
// equal token sequences: the names are plain identifiers T0, T1, ...
static_assert(std::meta::template_argument_list_for(std::meta::declaration_of(^^Unary))
              == std::meta::template_argument_list_for(std::meta::declaration_of(^^Unary)));

// DECIDED: is a fragment usable with a clone other than the one it was made from?
// §4.1 says each fragment is "usable only in the position it names".  Since
// the fragments are ordinary identifier tokens, nothing ties `T0` to one
// particular clone; assumed: no check, the tokens are looked up where they
// are injected like any others.
consteval {
  using namespace std::meta;
  auto args = template_argument_list_for(declaration_of(^^Unary));   // T0
  queue_injection(^^{
    template <class T0> using wrap_unary = Unary<\(args)>;           // hand-written head
  });
}
static_assert(std::is_same_v<wrap_unary<int>, Unary<int>>);
