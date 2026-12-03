// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-overloads.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.1, project form (macro_expr) — selection among annotated declarations is ordinary overload resolution: argument types, templates and deduction, constraints, cv/ref-qualifiers, ADL
// PROJECT DESIGN (milestones-r1.md M8): "lookup and overload resolution as
// for an ordinary call (member lookup, ADL, template deduction all as usual),
// used only to select the declaration".

#include <concepts>
#include <meta>
#include <string_view>

using seq = std::meta::token_sequence;

consteval auto r1(seq, seq args) -> seq { return ^^{ (static_cast<void>(\(args)), 1) }; }
consteval auto r2(seq, seq args) -> seq { return ^^{ (static_cast<void>(\(args)), 2) }; }
consteval auto r3(seq, seq args) -> seq { return ^^{ (static_cast<void>(\(args)), 3) }; }
consteval auto r4(seq, seq) -> seq { return ^^{ 4 }; }

// By argument type and count.
[[=std::meta::macro_expr(^^r1)]] decltype(auto) show(int) = default;
[[=std::meta::macro_expr(^^r2)]] decltype(auto) show(double) = default;
[[=std::meta::macro_expr(^^r3)]] decltype(auto) show(std::string_view) = default;
[[=std::meta::macro_expr(^^r4)]] decltype(auto) show(int, int) = default;
static_assert(show!(0) == 1);
static_assert(show!(0.5) == 2);
static_assert(show!("s") == 3);
static_assert(show!(1, 2) == 4);
static_assert(show!('c') == 1);                 // promotion beats conversion
constexpr int amb = show!(0L);                  // ambiguous
constexpr int none = show!(nullptr, nullptr);   // no viable declaration

// Templates: deduction and partial ordering.
template <class T> [[=std::meta::macro_expr(^^r1)]] decltype(auto) kind(T const&) = default;
template <class T> [[=std::meta::macro_expr(^^r2)]] decltype(auto) kind(T* const&) = default;
[[=std::meta::macro_expr(^^r3)]] decltype(auto) kind(long const&) = default;
constexpr int obj = 0;
static_assert(kind!(obj) == 1);
static_assert(kind!(&obj) == 2);
static_assert(kind!(0L) == 3);

// The typed `fwd` of §3.1: the impl has no type information of its own, but
// the annotation may depend on the template parameters of the declaration,
// so the deduced type reaches the impl as a template argument.
template <class T>
consteval auto fwd_impl(seq, seq args) -> seq {
  return ^^{ static_cast<\(^^T)&&>(\(args)) };  // \(^^T) is one token that is the type
}
template <class T>
[[=std::meta::macro_expr(^^fwd_impl<T>)]]
decltype(auto) fwd(T&& t) = default;
int g;
static_assert(std::same_as<decltype(fwd!(g)), int&>);
static_assert(std::same_as<decltype(fwd!(0)), int&&>);
// DECISION NEEDED: an annotation whose argument depends on the template parameters of the declaration.
// milestones-r1.md does not mention it.  Assumed: allowed; the annotation is
// instantiated with the selected specialization.  Without it a macro_expr
// impl cannot learn the type that selected it.

// Constraints and SFINAE.
template <std::integral T>       [[=std::meta::macro_expr(^^r1)]] decltype(auto) cls(T) = default;
template <std::floating_point T> [[=std::meta::macro_expr(^^r2)]] decltype(auto) cls(T) = default;
static_assert(cls!(1u) == 1);
static_assert(cls!(1.0f) == 2);
constexpr int no_cls = cls!("text");
// Member overloads: cv- and ref-qualifiers of the object expression.
consteval auto m1(seq receiver, seq) -> seq { return ^^{ (static_cast<void>(\(receiver)), 1) }; }
consteval auto m2(seq receiver, seq) -> seq { return ^^{ (static_cast<void>(\(receiver)), 2) }; }
consteval auto m3(seq receiver, seq) -> seq { return ^^{ (static_cast<void>(\(receiver)), 3) }; }
struct S {
  [[=std::meta::macro_expr(^^m1)]] friend decltype(auto) which(S&) = default;
  [[=std::meta::macro_expr(^^m2)]] friend decltype(auto) which(const S&) = default;
  [[=std::meta::macro_expr(^^m3)]] friend decltype(auto) which(S&&) = default;
};
constexpr int quals() {
  S s;
  const S cs{};
  return s.which!() * 100 + cs.which!() * 10 + S{}.which!();
}
static_assert(quals() == 123);

// ADL: a declaration found only through the argument's namespace.
namespace geo {
  struct Vec { int x, y; };
  constexpr int dot_fn(Vec a, Vec b) { return a.x * b.x + a.y * b.y; }
  consteval auto dot_impl(seq, seq args) -> seq { return ^^{ ::geo::dot_fn(\(args)) }; }
  [[=std::meta::macro_expr(^^dot_impl)]] decltype(auto) dot(Vec, Vec) = default;
}
constexpr geo::Vec a{1, 2}, b{3, 4};
static_assert(dot!(a, b) == 11);
static_assert(geo::dot!(a, b) == 11);
// DECISION NEEDED: `name!(args)` when unqualified lookup finds nothing and only ADL would.
// The path rule needs "a declaration with the annotation was found".
// Assumed: when ordinary lookup finds no function and the arguments parse as
// expressions, ADL is performed as for a call; if it finds an annotated
// declaration this is a macro_expr call, otherwise the name is undeclared.

// Annotated and ordinary functions in one overload set: the selected
// declaration decides (neg-use.C).
[[=std::meta::macro_expr(^^r1)]] decltype(auto) mixed(int) = default;
constexpr int mixed(double) { return -1; }
static_assert(mixed!(1) == 1);
static_assert(mixed(1.0) == -1);

// A deleted declaration that is selected.
[[=std::meta::macro_expr(^^r1)]] decltype(auto) only_int(int) = default;
decltype(auto) only_int(double) = delete;
static_assert(only_int!(1) == 1);
constexpr int del = only_int!(1.0);

// expected-error-re@-81 {{call of overloaded 'show{{.}}long int{{.}}' is ambiguous}}
// expected-error-re@-81 {{no matching function for call to 'show{{.}}std::nullptr_t, std::nullptr_t{{.}}}}
// expected-error-re@-48 {{no matching function for call to 'cls{{.}}const char {{.}}5{{..}}'}}
// expected-error-re@-5 {{'only_int!' selects 'decltype{{.}}auto{{.}} only_int{{.}}double{{.}}', which is not an}}
