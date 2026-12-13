// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-template-id-stream.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Project design (milestones-r1.md M7 + M8), example: a "stream" chain built from receiver macros, TypeScript-style arrow functions, and an expression macro with a template template argument
//
//   xs.stream!{}.map!{ v => std::to_string(v) }.filter!{ s => s.size() > 1 }.collect<std::list>!{}
//
// stream / map / filter / reduce / map_fn are raw-token receiver macros
// (M7); `lambda` is a raw-token macro (M4) that turns `a, b => a + b` into
// `[&](auto&& a, auto&& b) -> decltype(auto) { return (a + b); }`; `collect`
// is an expression macro (M8) declared outside every class, called
// member-style with explicit template arguments.
//
// Exercised: a macro call inside another macro's expansion (map expands to
// `... lambda!{ ... } ...`), a macro call written inside another macro's
// arguments (`.map_fn!{ lambda!{ ... } }`), receiver chains several levels
// deep (the receiver of each stage is the token text of everything before
// its dot, parsed again inside the stage's expansion).

#include <algorithm>
#include <list>
#include <meta>
#include <gtl/tokens>
#include <ranges>
#include <string>
#include <vector>

using seq = std::meta::token_sequence;

consteval bool is(std::meta::token t, std::meta::punctuator p) {
  return std::meta::token_kind_of(t) == std::meta::token_kind::punctuator
	 and std::meta::punctuator_of(t) == p;
}

// lambda!{ params => body }: split at the first `=` `>` outside brackets.
//   lambda!{ a, b => a + b }     lambda!{ (a, b) => a + b }
//   lambda!{ () => 42 }          lambda!{ v => { auto s = f(v); return s; } }
consteval auto lambda(seq, seq args) -> seq {
  using enum std::meta::punctuator;
  std::size_t pos = args.size();
  int depth = 0;
  for (std::size_t i = 0; i + 1 < args.size(); ++i) {
    auto t = args[i];
    if (is(t, left_paren) or is(t, left_square) or is(t, left_brace)) ++depth;
    else if (is(t, right_paren) or is(t, right_square) or is(t, right_brace)) --depth;
    else if (depth == 0 and is(t, equal) and is(args[i + 1], greater)) { pos = i; break; }
  }
  if (pos == args.size())
    throw std::meta::exception("lambda!{ params => body }: no '=>' found", ^^lambda);
  seq params = args.subseq(0, pos);
  seq body = args.subseq(pos + 2);
  if (not params.empty() and is(params.front(), left_paren) and is(params.back(), right_paren))
    params = params.subseq(1, params.size() - 2);
  seq decls;
  if (not params.empty())
    for (seq name : gtl::split_commas(params)) {
      if (not decls.empty()) decls += ^^{ , };
      decls += ^^{ auto&& \(name) };
    }
  if (not body.empty() and is(body.front(), left_brace))
    return ^^{ [&](\(decls)) -> decltype(auto) \(body) };
  return ^^{ [&](\(decls)) -> decltype(auto) { return (\(body)); } };
} consteval lambda!(...) = lambda; consteval lambda!(this auto&&, ...) = lambda;

consteval auto stream(seq receiver, seq) -> seq {
  return ^^{ (\(receiver) | std::views::all) };
} consteval stream!(this auto&&, ...) = stream;
consteval auto map(seq receiver, seq args) -> seq {
  return ^^{ (\(receiver) | std::views::transform(lambda!{ \(args) })) };
} consteval map!(this auto&&, ...) = map;
consteval auto filter(seq receiver, seq args) -> seq {
  return ^^{ (\(receiver) | std::views::filter(lambda!{ \(args) })) };
} consteval filter!(this auto&&, ...) = filter;
// A callable expression, used as it is.
consteval auto map_fn(seq receiver, seq args) -> seq {
  return ^^{ (\(receiver) | std::views::transform(\(args))) };
} consteval map_fn!(this auto&&, ...) = map_fn;
// reduce!{ init, (acc, v) => acc + v }
consteval auto reduce(seq receiver, seq args) -> seq {
  seq init = gtl::split_commas(args)[0];
  seq fn = args.subseq(init.size() + 1);
  return ^^{ std::ranges::fold_left(\(receiver), \(init), lambda!{ \(fn) }) };
} consteval reduce!(...) = reduce; consteval reduce!(this auto&&, ...) = reduce;

template <template <class...> class C>
consteval auto collect_impl(seq receiver, seq args) -> seq {
  // xs.collect<C>!{}: the object is the receiver; collect<C>!(xs): it is args.
  return ^^{ std::ranges::to<\(^^C)>(\(receiver.empty() ? args : receiver)) };
}
template <template <class...> class C, class R>
consteval collect!(this R&&) = collect_impl<C>; template <template <class...> class C, class R> consteval collect_from!(R&&) = collect_impl<C>;

std::string twice(const std::string& s) { return s + s; }

int main() {
  std::vector<int> xs{1, 5, 10, 50, 100};

  // lambda! on its own.
  auto add = lambda!{ a, b => a + b };
  auto add2 = lambda!{ (a, b) => a + b };
  auto answer = lambda!{ () => 42 };
  auto text = lambda!{ v => { auto s = std::to_string(v); return s + "!"; } };
  int k = 3;
  auto plus_k = lambda!{ v => v + k };                  // captures by reference
  k = 4;
  if (add(1, 2) != 3 or add2(std::string("a"), "b") != "ab" or answer() != 42
      or text(7) != "7!" or plus_k(1) != 5)
    __builtin_abort();

  // The chain.
  auto r = xs.stream!{}.map!{ v => std::to_string(v) }.filter!{ s => s.size() > 1 }.collect<std::list>!{};
  static_assert(__is_same(decltype(r), std::list<std::string>));
  if (r != std::list<std::string>{"10", "50", "100"}) __builtin_abort();

  // A block body, and a macro call written by the user inside a macro's
  // arguments.
  auto r2 = xs.stream!{}
	      .map!{ v => { auto s = std::to_string(v); return s + "!"; } }
	      .map_fn!{ lambda!{ s => s.size() } }
	      .map_fn!{ lambda!{ n => n * k } }
	      .collect<std::vector>!{};
  if (r2 != std::vector<std::size_t>{8, 8, 12, 12, 16}) __builtin_abort();

  // An ordinary callable.
  auto r3 = xs.stream!{}.map!{ v => std::to_string(v) }.map_fn!{ twice }.collect<std::vector>!{};
  if (r3 != std::vector<std::string>{"11", "55", "1010", "5050", "100100"}) __builtin_abort();

  // Two parameters.
  int sum = xs.stream!{}.filter!{ v => v % 10 == 0 }.reduce!{ 0, (acc, v) => acc + v };
  if (sum != 160) __builtin_abort();
  auto joined = xs.stream!{}.map!{ v => std::to_string(v) }
		  .reduce!{ std::string(), (acc, s) => acc + s + "," };
  if (joined != "1,5,10,50,100,") __builtin_abort();

  // The plain form (a second name: one parameter list has one form), and other containers.
  auto r4 = collect_from<std::list>!(xs);
  static_assert(__is_same(decltype(r4), std::list<int>));
  auto& ref = xs;
  auto r5 = ref.collect<std::vector>!{};
  if (r4.size() != 5 or r5 != xs) __builtin_abort();
}
