// Converted from gcc/testsuite/g++.dg/token-injection/interp-pack.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — pack expansion inside an interpolation: \(e...) interpolates every element, delimited by commas
// "Special syntax is necessary here because ... outside of an interpolation
// is always a token, never a pack expansion."

#include <meta>

using std::meta::token_sequence;

// A pack of values: one value token per element.
template <int... Is>
consteval token_sequence values() { return ^^{ f(\(std::meta::reflect_constant(Is)...)) }; }
static_assert(values<1, 2, 3>() == ^^{ f(\(std::meta::reflect_constant(1)), \(std::meta::reflect_constant(2)), \(std::meta::reflect_constant(3))) });
static_assert(values<1, 2, 3>().size() == 8);
static_assert(values<7>() == ^^{ f(\(std::meta::reflect_constant(7))) });              // one element: no comma
static_assert(values<>() == ^^{ f() });                   // empty pack: nothing

// A pack of reflections: one entity token per element.
template <class... Ts>
consteval token_sequence types() { return ^^{ std::tuple<\(^^Ts...)> }; }
static_assert(types<int, char>() == ^^{ std::tuple<\(^^int), \(^^char)> });
static_assert(types<>() == ^^{ std::tuple<> });

// A pack of token sequences: each element's tokens, commas between elements.
consteval token_sequence join(auto... pieces) { return ^^{ \(pieces...) }; }
static_assert(join(^^{ a }, ^^{ b c }, ^^{ d }) == ^^{ a, b c, d });
static_assert(join(^^{ a }) == ^^{ a });
static_assert(join().empty());
// An empty element still takes its place between delimiters (unlike
// list_builder, which skips empty pieces).
// DECIDED (see IMPLEMENTATION_NOTES.md): empty elements in a pack interpolation — not stated.
// Implemented: the delimiter is emitted per element, empty or not.
static_assert(join(^^{ a }, ^^{ }, ^^{ b }) == ^^{ a, , b });

// A pack of tokens.
consteval token_sequence names(auto... ks) { return ^^{ \(std::meta::id("p", ks)...) }; }
static_assert(names(0, 1, 2) == ^^{ p0, p1, p2 });

// The pattern is an arbitrary expression containing the pack, as in an
// ordinary pack expansion.
template <int... Is>
consteval token_sequence doubled() { return ^^{ \(std::meta::reflect_constant((Is * 2))...) }; }
static_assert(doubled<1, 2>() == ^^{ \(std::meta::reflect_constant(2)), \(std::meta::reflect_constant(4)) });

// The pattern may itself be a literal with its own interpolations; those
// bind to the inner literal (§3.10) and see the pack element.
template <int... Is>
consteval token_sequence params() {
  return ^^{ void g(\(^^{ int \(std::meta::id("p", Is)) }...)); };
}
static_assert(params<0, 1>() == ^^{ void g(int p0, int p1); });

// Mixed kinds in one pack: each element is dispatched on its own type.
consteval token_sequence mixed(auto... xs) { return ^^{ { \(xs...) } }; }
static_assert(mixed(std::meta::reflect_constant(1), ^^int, ^^{ a + b }, std::meta::id("n"))
              == ^^{ { \(std::meta::reflect_constant(1)), \(^^int), a + b, n } });

// The §3.9 shape without the macro: typed macro parameters arrive as a pack
// of reflections, forwarded as `\(args...)` (project form of §3.10 as well).
template <class... Args>
consteval token_sequence call_with(Args... args) { return ^^{ do_log(level, \(args...)) }; }
static_assert(call_with(^^int, ^^long) == ^^{ do_log(level, \(^^int), \(^^long)) });

// `...` written outside an interpolation is just the token.
template <class... Ts>
consteval token_sequence outside() { return ^^{ Ts... }; }
static_assert(outside<int, long>() == ^^{ Ts... });
static_assert(outside<int, long>().size() == 2);

// More than one interpolation in a literal can expand the same pack.
template <int... Is>
consteval token_sequence twice() { return ^^{ a(\(std::meta::reflect_constant(Is)...)) b(\(std::meta::reflect_constant(Is)...)) }; }
static_assert(twice<1, 2>() == ^^{ a(\(std::meta::reflect_constant(1)), \(std::meta::reflect_constant(2))) b(\(std::meta::reflect_constant(1)), \(std::meta::reflect_constant(2))) });
