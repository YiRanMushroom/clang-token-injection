// Converted from gcc/testsuite/g++.dg/token-injection/clone-template-parameter-list-for.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.9 — template_parameter_list_for(d): the template parameters of a cloned declaration as tokens, with or without default arguments
// §4.1: -> token_sequence, e.g. `class T0, size_t T1, class... T2`, used inside
// a written template<...>; option {.defaults = false}.
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <cstddef>
#include <meta>
#include <gtl/tokens>
#include <type_traits>

template <class A, std::size_t N, class... Rest>
struct Shape { };

template <class A, class B = int, int V = 7>
struct WithDefaults { };

template <template <class...> class TT, auto X>
struct Exotic { };

// Compare as token sequences against what §4.1 documents.
// TODO(api): the comment in §4.1 writes `size_t T1`; a type written by the
// compiler is more plausibly an entity token for std::size_t than the
// identifier `size_t`, so the whole list is not compared with a written
// literal: only its length (9 tokens either way) and the parameter name.
consteval bool spelled_as_documented() {
  using namespace std::meta;
  auto d = declaration_of(^^Shape);
  return template_parameter_list_for(d).size() == ^^{ class T0, size_t T1, class... T2 }.size()
      && template_parameter_list_for(d)[1] == ^^{ T0 }
      && template_argument_list_for(d) == ^^{ T0, T1, T2... };
}
static_assert(spelled_as_documented());

// By use: a variable template declared with the cloned head, specialized on
// the source template (the §2.9 pattern).
template <class T> constexpr int arity = -1;

consteval void inject_arity(std::meta::info tmpl) {
  using namespace std::meta;
  auto d = declaration_of(tmpl);
  auto head = template_parameter_list_for(d, {.defaults = false});
  auto args = template_argument_list_for(d);
  queue_injection(^^::, ^^{
    template <\(head)>
    constexpr int arity<\(tmpl)<\(args)>> = \(std::meta::reflect_constant(gtl::split_commas(args).size()));
  });
}
consteval { inject_arity(^^Shape); }
consteval { inject_arity(^^WithDefaults); }
consteval { inject_arity(^^Exotic); }

static_assert(arity<Shape<int, 3, char, long>> == 3);
static_assert(arity<Shape<int, 3>> == 3);
static_assert(arity<WithDefaults<char>> == 3);
template <class...> struct Pack { };
static_assert(arity<Exotic<Pack, 'c'>> == 2);
static_assert(arity<int> == -1);

// defaults = true (the default): the default template arguments are part of
// the list, so a new primary template declared with it has them.
consteval {
  using namespace std::meta;
  auto d = declaration_of(^^WithDefaults);
  auto head = template_parameter_list_for(d);
  queue_injection(^^{
    template <\(head)> struct Mirror { using second = T1; static constexpr int third = T2; };
  });
}
static_assert(std::is_same_v<Mirror<char>::second, int>);
static_assert(Mirror<char>::third == 7);

// defaults = false on a partial specialization is required: a partial
// specialization may not have default template arguments.
consteval {
  using namespace std::meta;
  auto d = declaration_of(^^WithDefaults);
  auto head = template_parameter_list_for(d);          // defaults kept
  auto args = template_argument_list_for(d);
  queue_injection(^^{
    template <\(head)>
    constexpr int arity<\(^^WithDefaults)<\(args)> const> = 0;   // expected-error {{}}
  });
}

// A function template's parameters work the same way.
struct Fn { template <class K, class V = K> static V convert(K k) { return V(k); } };
consteval {
  using namespace std::meta;
  auto d = declaration_of(^^Fn::convert);
  queue_injection(^^{
    template <\(template_parameter_list_for(d))>
    constexpr bool same_kv = std::is_same_v<T0, T1>;
  });
}
static_assert(same_kv<int>);
static_assert(!same_kv<int, long>);

// Not a template: nothing to list.
// DECISION NEEDED: template_parameter_list_for on a description of a non-template.
// Assumed: an empty sequence, not an exception (so generic code can test .empty()).
void plain();
static_assert(std::meta::template_parameter_list_for(std::meta::declaration_of(^^plain)).empty());
