// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-template-id-stream-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify %s
// Project design (milestones-r1.md M7 + M8), example: errors of the stream / arrow-function macros of macro-expr-template-id-stream.C
//
// A macro reports a misuse by throwing std::meta::exception: the
// diagnostic is "uncaught exception of type 'std::meta::exception'; 'what()':
// '...'" at the throw, with "in expansion of macro" notes for the call.

#include <list>
#include <meta>
#include <ranges>
#include <vector>

using seq = std::meta::token_sequence;

consteval bool is(std::meta::token t, std::meta::punctuator p) {
  return std::meta::token_kind_of(t) == std::meta::token_kind::punctuator
	 and std::meta::punctuator_of(t) == p;
}
consteval auto lambda(seq, seq args) -> seq {
  using enum std::meta::punctuator;
  for (std::size_t i = 0; i + 1 < args.size(); ++i)
    if (is(args[i], equal) and is(args[i + 1], greater))
      return ^^{ [&](auto&& \(args.subseq(0, i))) -> decltype(auto) { return (\(args.subseq(i + 2))); } };
  throw std::meta::exception("lambda!{ params => body }: no '=>' found", ^^lambda);
} consteval lambda!(...) = lambda;
consteval auto map(seq receiver, seq args) -> seq {
  return ^^{ (\(receiver) | std::views::transform(lambda!{ \(args) })) };
} consteval map!(this auto&&, ...) = map;
template <template <class...> class C>
consteval auto collect_impl(seq receiver, seq) -> seq {
  return ^^{ std::ranges::to<\(^^C)>(\(receiver)) };
}
template <template <class...> class C, class R>
consteval collect!(this R&&) = collect_impl<C>;

void use(std::vector<int> xs) {
auto e1 = lambda!{ 42 };                                // no `=>` expected-note {{in call to 'lambda(}}
auto e2 = xs.map!{ v + 1 };                             // the same, from inside map's expansion expected-note {{in expansion of macro 'map'}} expected-note {{in call to 'lambda(}}
auto e3 = xs.collect<int>!{};                           // int is not a template
auto e4 = xs.collect!{};                                // C cannot be deduced
auto e5 = xs.map<int>!{ v => v };                       // map!(this auto&&, ...) is a template: int is its receiver type
auto ok = xs.map!{ v => v + 1 }.collect<std::list>!{};
}

// clang: Clang's wording: the failed evaluation is the error, the exception
// a note (also for the call inside map's expansion, reported at the call of
// map); one error for collect<int>, the reasons are notes.
// expected-error@39 {{expansion of macro 'lambda!' is not a constant expression}}
// expected-note@26 2 {{uncaught exception of type 'std::meta::exception': 'lambda!{ params => body }: no '=>' found'}}
// expected-error@40 {{expansion of macro 'lambda!' is not a constant expression}}
// expected-note@40 {{in expansion of macro 'map'}}
// expected-error@41 {{no macro 'collect!' accepts the arguments}}
// expected-note@36 {{candidate template ignored: template argument for template template parameter must be a class template or type alias template for template parameter 'C'}}
// expected-error@42 {{no macro 'collect!' accepts the arguments}}
// expected-note@36 {{candidate template ignored: couldn't infer template argument 'C'}}
// expected-error@43 {{no macro 'map!' accepts the arguments}}
// expected-note@30 {{candidate function template not viable: no known conversion from 'std::vector<int>' to 'int' for 1st argument}}
