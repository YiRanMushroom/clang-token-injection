// Converted from gcc/testsuite/g++.dg/token-injection/interp-dollar-nested-and-pack.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §4.2 — the $ spelling with nested literals (binds to the innermost literal, §3.10) and with pack expansion

#include <meta>

// --- Nested literals.  §3.10: an interpolation is associated with the
// innermost token sequence literal it is found in.  The rule is stated for
// \(e); ${e} and $e are the same interpolator in another spelling.

// The inner literal's interpolation is not evaluated when the outer literal
// is: `level` does not exist here, and that is fine.
constexpr std::meta::token_sequence outer = ^^{
  constexpr int level = 1;
  auto inner = ^^{ f($level) };
};

// Same thing in the three spellings: none is evaluated by the outer literal.
// An unevaluated inner interpolation is the tokens it is written with, so
// the three spellings are three different token sequences.
static_assert(^^{ auto t = ^^{ $level }; } != ^^{ auto t = ^^{ \(level) }; });
static_assert(^^{ auto t = ^^{ ${level} }; } != ^^{ auto t = ^^{ \(level) }; });
static_assert(^^{ auto t = ^^{ $level }; } == ^^{ auto t = ^^{ $level }; });
static_assert(^^{ auto t = ^^{ ${level} }; }.size() == 11);

// An interpolation written directly in the outer literal is evaluated now.
consteval std::meta::token_sequence gen(int n) {
  auto name = std::meta::id("v", n);
  return ^^{ auto $name = ^^{ x }; int k = ${std::meta::reflect_constant(n)}; };
}
static_assert(gen(1) == ^^{ auto v1 = ^^{ x }; int k = \(std::meta::reflect_constant(1)); });

// A literal inside the expression of ${...} is an ordinary nested
// expression, evaluated with it.
static_assert(^^{ x ${^^{ y z }} } == ^^{ x y z });
constexpr std::meta::info n = std::meta::reflect_constant(3);
static_assert(^^{ ${^^{ a $n }} } == ^^{ a \(n) });
static_assert(^^{ ${^^{ ${^^{ deep }} }} } == ^^{ deep });

// \$e in an inner literal is kept as written, backslash included, until the
// inner literal is parsed.
static_assert(^^{ auto t = ^^{ \$n }; }.size() == 9);

// --- Pack expansion.  §2 intro defines `\(e...)` and `\(e...; sep)`; §4.2
// lists `${e}` as the same operator in another spelling and shows no pack
// form.
// Pack expansion in the $ spelling — `${e...}` and
// `${e...; sep}` are accepted and mean what `\(e...)` and `\(e...; sep)`
// mean.  `$e...` without braces is NOT a pack interpolation: the
// interpolated expression is the single identifier `e`, which names an
// unexpanded pack, and `...` would be a plain token.
template <class... Ts>
consteval std::meta::token_sequence types() {
  return ^^{ ${^^Ts...} };
}
static_assert(types<int, char>() == ^^{ \(^^int), \(^^char) });
static_assert(types<>().empty());

template <int... Ns>
consteval std::meta::token_sequence sum() {
  return ^^{ ${std::meta::reflect_constant(Ns)...; ^^{ + }} };
}
static_assert(sum<1, 2, 3>() == ^^{ \(std::meta::reflect_constant(1)) + \(std::meta::reflect_constant(2)) + \(std::meta::reflect_constant(3)) });

template <int... Ns>
consteval std::meta::token_sequence same_as_backslash() {
  return ^^{ ${std::meta::reflect_constant(Ns)...} ; \(std::meta::reflect_constant(Ns)...) };
}
static_assert(same_as_backslash<1, 2>() == ^^{ \(std::meta::reflect_constant(1)), \(std::meta::reflect_constant(2)) ; \(std::meta::reflect_constant(1)), \(std::meta::reflect_constant(2)) });

template <int... Ns>
consteval std::meta::token_sequence unbraced() {
  return ^^{ $Ns... };   // expected-error {{}}
}

// The separator may itself be written with any spelling of the outer
// operator's expression syntax; it is an expression, not literal contents.
constexpr std::meta::token_sequence sep = ^^{ and };
template <int... Ns>
consteval std::meta::token_sequence joined() {
  return ^^{ ${std::meta::reflect_constant(Ns)...; sep} };
}
static_assert(joined<1, 2>() == ^^{ \(std::meta::reflect_constant(1)) and \(std::meta::reflect_constant(2)) });
