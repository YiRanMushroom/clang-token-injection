// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-operator-overloads.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.4, project form (macro_expr) — annotated operators take part in ordinary operator overload resolution: selected by operand type, mixed with unannotated and built-in candidates, found by ADL
// PROJECT DESIGN (milestones-r1.md M8, operator form): the expansion happens
// "when overload resolution selects the annotated declaration".
// Operand passing (user decision 2026-12-01): like a.f!(b), the left (or only)
// operand's tokens are the receiver and the right operand's tokens are args.

#include <concepts>
#include <meta>

using seq = std::meta::token_sequence;

namespace lib {
  struct Meters { double v; };
  struct Seconds { double v; };
  struct Speed { double v; };

  consteval auto add_impl(seq receiver, seq args) -> seq {
    return ^^{ ::lib::Meters{(\(receiver)).v + (\(args)).v} };
  }
  consteval auto div_impl(seq receiver, seq args) -> seq {
    return ^^{ ::lib::Speed{(\(receiver)).v / (\(args)).v} };
  }
  consteval auto scale_impl(seq receiver, seq args) -> seq {
    return ^^{ ::lib::Meters{(\(receiver)).v * (\(args))} };
  }

  // Three annotated operators and an ordinary one, by operand type.
  [[=std::meta::macro_expr(^^add_impl)]]   decltype(auto) operator+(Meters, Meters) = default;
  [[=std::meta::macro_expr(^^div_impl)]]   decltype(auto) operator/(Meters, Seconds) = default;
  [[=std::meta::macro_expr(^^scale_impl)]] decltype(auto) operator*(Meters, double) = default;
  constexpr Seconds operator+(Seconds a, Seconds b) { return {a.v + b.v}; }
}

constexpr lib::Meters m{6};
constexpr lib::Seconds s{2};
// Found by ADL, like any operator.
static_assert((m + m).v == 12);
static_assert((m / s).v == 3);
static_assert((m * 2.0).v == 12);
static_assert((s + s).v == 4);                  // the ordinary function, an ordinary call
static_assert(std::same_as<decltype(m / s), lib::Speed>);
static_assert(1 + 1 == 2);                      // built-in

// No conversion of operands: the impl sees `2`, not a double.
static_assert((m * 2).v == 12);                 // selected through int -> double; expands to Meters{(m).v * (2)}

// Errors of overload resolution are the usual ones.
auto e1 = s / m;                                // no match
auto e2 = m * m;

// Operator templates and constraints.
consteval auto eq_impl(seq receiver, seq args) -> seq {
  return ^^{ ((\(receiver)).v == (\(args)).v) };
}
template <class T>
concept quantity = requires (T t) { { t.v } -> std::convertible_to<double>; };
template <quantity T>
[[=std::meta::macro_expr(^^eq_impl)]] decltype(auto) operator==(T, T) = default;
static_assert(m == m and s == s);
// DECISION NEEDED: rewritten candidates (`a != b` from an annotated operator==, reversed operands, `<=>`).
// Assumed: a rewritten candidate that selects an annotated declaration is an
// error; only the operator as written expands.  (The alternative needs a
// rule for what args holds for a reversed or negated rewrite.)
constexpr bool e3 = m != m;

// Compound expressions: each selected operator expands on its own operands'
// tokens, which may themselves contain operator uses that expand later.
static_assert(((m + m) / s).v == 6);            // args of `/`: ( m + m ) , s
static_assert((m + m + m).v == 18);             // args of the outer `+`: m + m , m

// expected-error-re@-23 {{no match for 'operator{{.}}' in 's {{.}} m' {{.}}operand types are 'const lib::Sec}}
// expected-error-re@-23 {{no match for 'operator{{.}}' in 'm {{.}} m' {{.}}operand types are 'const lib::Met}}
// expected-error-re@-9 {{expression macro 'decltype{{.}}auto{{.}} operator=={{.}}T, T{{.}} {{.}}with T = lib::Meter}}
