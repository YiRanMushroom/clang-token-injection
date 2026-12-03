// Converted from gcc/testsuite/g++.dg/token-injection/lexical-template.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro -Xclang -fmacro-lookup=lexical %s -o %t
// RUN: %t
// PROJECT DESIGN (user decision 2026-12-02): with -fmacro-lookup=lexical
// a macro call with a type-dependent receiver expands at the definition of
// the template; the expansion is template code and computes the right value
// when the template is instantiated.  No region waits for the instantiation,
// so macro_expansion_context() is the template.

#include <meta>
#include <ranges>
#include <string_view>
#include <vector>

using seq = std::meta::token_sequence;

struct S { int v; using type = long; };
struct W { double v; };

consteval seq twice(seq r, seq) { return ^^{ ((\(r)).v * 2) }; }
consteval seq decl(seq r, seq a) { return ^^{ int \(a) = \(r).v; }; }
consteval seq tty(seq r, seq) { return ^^{ typename decltype(\(r))::type }; }
consteval seq is_spec(seq, seq) {
  return has_template_arguments(std::meta::macro_expansion_context())
	 ? ^^{ true } : ^^{ false };
}
consteval seq ctx(seq, seq) {
  return ^^{ std::string_view(\(std::meta::str_lit(display_string_of(std::meta::macro_expansion_context())))) };
}

// map!{ v => body } and filter!{ v => body }: the name before `=>` is the
// parameter of a lambda.
consteval seq lam(seq args) {
  return ^^{ [&](auto&& \(args.subseq(0, 1))) { return (\(args.subseq(3))); } };
}
consteval seq map(seq r, seq a) { return ^^{ (\(r) | std::views::transform(\(lam(a)))) }; }
consteval seq filter(seq r, seq a) { return ^^{ (\(r) | std::views::filter(\(lam(a)))) }; }

template <class T> int f(T t) { return t.twice!() + 1; }
template <class T> auto fw(T t) { return t.twice! + 1; }
// The declaration made by the expansion is visible after the call.
template <class T> constexpr int g(T t) { t.decl!(k); return k; }
template <class T> constexpr long h(T t) { t.tty!() x = t.v; return x; }

// A member of a class template with a dependent receiver.
template <class T> struct Box {
  T t;
  constexpr auto get() const { return t.twice!(); }
  constexpr bool spec() const { (void) t.twice!(); return is_spec!(); }
};

template <class T> constexpr bool spec_after(T t) { (void) t.twice!(); return is_spec!(); }
template <class T> std::string_view where(T t) { (void) t.twice!(); auto s = ctx!(); return s; }

// A receiver chain on a dependent range.
template <class R> int chain(const R& xs) {
  int sum = 0;
  for (int v : xs.map!{ v => v * 10 }.filter!{ v => v > 15 })
    sum += v;
  return sum;
}

static_assert(g(S{3}) == 3);
static_assert(h(S{4}) == 4);
static_assert(Box<S>{{5}}.get() == 10);
static_assert(!Box<S>{{5}}.spec());
static_assert(!spec_after(S{1}));

int main()
{
  if (f(S{3}) != 7 || fw(W{1.5}) != 4.0)
    __builtin_abort();
  if (Box<W>{{2.5}}.get() != 5.0)
    __builtin_abort();
  std::string_view w = where(S{1});
  if (w.find("with") != w.npos || w.find("where") == w.npos)
    __builtin_abort();
  std::vector<int> xs{1, 2, 3};
  if (chain(xs) != 50)
    __builtin_abort();
}
