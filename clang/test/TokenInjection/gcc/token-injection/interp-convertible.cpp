// Converted from gcc/testsuite/g++.dg/token-injection/interp-convertible.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — interpolation dispatch looks at conversions: a type convertible to token_sequence takes case 1, else convertible to info takes case 2
// "If e is (or is convertible to) token_sequence ... Otherwise, if e is (or
// is convertible to) info ..."  The paper's own instance is list_builder,
// interpolated as `\(params)` throughout §2.1.

#include <meta>
#include <gtl/tokens>
#include <type_traits>
#include <vector>

using std::meta::token_sequence;

// list_builder: `consteval operator token_sequence() const`.
consteval token_sequence with_builder() {
  auto params = gtl::list_builder(^^{ , });
  params += ^^{ void const* obj };
  params += ^^{ int p0 };
  return ^^{ +[](\(params)) { } };
}
static_assert(with_builder() == ^^{ +[](void const* obj, int p0) { } });
static_assert(with_builder().size() == 14);       // the tokens, not one artificial token

consteval token_sequence with_empty_builder() {
  auto none = gtl::list_builder();
  return ^^{ f(\(none)) };
}
static_assert(with_empty_builder() == ^^{ f() });

// §2.2 writes `\(fmt_body);` for a builder holding statements.
consteval token_sequence statements() {
  auto fmt_body = gtl::list_builder();
  fmt_body += ^^{ a(); };
  fmt_body += ^^{ return out; };
  return ^^{ { \(fmt_body) } };
}
static_assert(statements() == ^^{ { a(); return out; } });

// A user type with a conversion to token_sequence behaves the same.
struct Wrapped {
  token_sequence inner;
  consteval operator token_sequence() const { return ^^{ ( \(inner) ) }; }
};
static_assert(^^{ x * \(Wrapped{^^{ a + b }}) } == ^^{ x * ( a + b ) });

// A user type with a conversion to info: case 2, one entity token.
struct TypeRef {
  std::meta::info r;
  consteval operator std::meta::info() const { return r; }
};
static_assert(^^{ \(TypeRef{^^int}) x; } == ^^{ \(^^int) x; });
static_assert((^^{ \(TypeRef{^^int}) }).size() == 1);

// Convertible to both: the order of the list decides, token_sequence first.
struct Both {
  consteval operator token_sequence() const { return ^^{ as tokens }; }
  consteval operator std::meta::info() const { return ^^int; }
};
static_assert(^^{ \(Both{}) } == ^^{ as tokens });

// A single token is not convertible to token_sequence; it is case 3 and
// yields the same one token either way.
static_assert(^^{ \((^^{ a b })[1]) } == ^^{ b });

// A braced initializer_list<token> is not an expression; write the type.
static_assert(^^{ \(token_sequence{std::meta::id("a"), std::meta::id("b")}) } == ^^{ a b });

// DECIDED (see IMPLEMENTATION_NOTES.md): which conversions count for interpolation dispatch — "is
// convertible to" is not defined further.  Implemented: implicit
// conversions only (std::is_convertible).  A type whose conversion function
// is explicit, and a range of tokens such as std::vector<token> (the
// token_sequence constructor from a range is explicit), do not take case 1;
// they fall through to case 4 (a value token), where whether such a type is
// accepted at all is the open question recorded in m1.  Only the portable
// spelling is tested: convert explicitly, then interpolate.
struct ExplicitOnly {
  consteval explicit operator token_sequence() const { return ^^{ hidden }; }
};
static_assert(!std::is_convertible_v<ExplicitOnly, token_sequence>);
static_assert((^^{ \(token_sequence(ExplicitOnly{})) }) == ^^{ hidden });
consteval bool vector_of_tokens() {
  auto src = ^^{ a b };
  std::vector<std::meta::token> v(src.begin(), src.end());
  return ^^{ [ \(token_sequence(v)) ] } == ^^{ [ a b ] };
}
static_assert(vector_of_tokens());
