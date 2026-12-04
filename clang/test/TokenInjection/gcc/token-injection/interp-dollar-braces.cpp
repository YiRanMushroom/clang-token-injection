// Converted from gcc/testsuite/g++.dg/token-injection/interp-dollar-braces.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §4.2 — ${e} is an equivalent spelling of \(e): same type dispatch, same result, for an arbitrary expression e
// Last item of M2 (milestones-r1.md).  The exit examples stay in the \(e)
// spelling so that they do not depend on this item.

#include <meta>
#include <string_view>
#include <vector>

constexpr std::meta::info n = std::meta::reflect_constant(3);
constexpr std::meta::token_sequence seq = ^^{ a b };

// Dispatch case 1: a token_sequence (or something convertible to one) is
// inserted in place.
static_assert(^^{ [ ${seq} ] } == ^^{ [ a b ] });
static_assert(^^{ [ ${seq} ] } == ^^{ [ \(seq) ] });
static_assert(^^{ ${^^{ }} }.empty());
static_assert(^^{ ${seq + ^^{ c }} } == ^^{ a b c });
static_assert(^^{ ${seq.subseq(1)} } == ^^{ b });

consteval bool with_list_builder() {
  auto lb = std::meta::list_builder(^^{ , });
  lb += ^^{ int x };
  lb += ^^{ int y };
  return ^^{ f(${lb}) } == ^^{ f(int x, int y) }
      && ^^{ f(${lb}) } == ^^{ f(\(lb)) };
}
static_assert(with_list_builder());

// Dispatch case 2: a reflection becomes one entity token.
static_assert(^^{ ${^^int} }.size() == 1);
static_assert(^^{ ${^^int} v; } == ^^{ \(^^int) v; });
static_assert(^^{ ${^^std::vector<int>} }.size() == 1);
static_assert(^^{ ${^^int} } != ^^{ int });        // the type, not the keyword

// Dispatch case 3: token / operators / punctuator become that token.
static_assert(^^{ a ${std::meta::operators::op_equals_equals} b } == ^^{ a == b });
static_assert(^^{ ${std::meta::id("get_", 1)} } == ^^{ get_1 });
static_assert(^^{ ${seq[0]} } == ^^{ a });
static_assert(^^{ ${std::meta::str_lit("x", 1)} } == ^^{ "x1" });

// Dispatch case 4: a reflection (here of a constant) is one entity token;
// a plain value is an error, it is written as reflect_constant(v).
static_assert(^^{ x ${n} } == ^^{ x \(n) });
static_assert(^^{ x ${std::meta::reflect_constant([:n:] + 1)} } == ^^{ x \(std::meta::reflect_constant([:n:] + 1)) });
static_assert(^^{ x ${std::meta::reflect_constant([:n:] + 1)} } == ^^{ x \(std::meta::reflect_constant(4)) });
static_assert(^^{ ${n} }.size() == 1);
static_assert(^^{ ${std::meta::reflect_constant(seq.size())} } == ^^{ \(std::meta::reflect_constant(seq.size())) });
static_assert(^^{ ${std::meta::str_lit(std::string_view("s"))} } == ^^{ \(std::meta::str_lit(std::string_view("s"))) });

// The expression may itself contain braces; the interpolation ends at the
// matching `}`.
struct P { int a, b; };
static_assert(^^{ ${std::meta::reflect_constant(P{1, 2}.b)} } == ^^{ \(std::meta::reflect_constant(2)) });
static_assert(^^{ ${std::meta::reflect_constant([]{ return 5; }())} } == ^^{ \(std::meta::reflect_constant(5)) });

// Both spellings can be mixed in one literal, and adjacent interpolations do
// not paste.
static_assert(^^{ ${n} \(n) ${seq}\(seq) } == ^^{ \(n) \(n) a b a b });
static_assert(^^{ ${std::meta::id("a")}${std::meta::id("b")} } == ^^{ a b });

// Like \(e), the expression is parsed where the literal is written ...
consteval std::meta::token_sequence gen(int k) {
  return ^^{ int ${std::meta::id("v", k)} = ${std::meta::reflect_constant(k)}; };
}
static_assert(gen(1) == ^^{ int v1 = \(std::meta::reflect_constant(1)); });
static_assert(gen(1) != gen(2));

// ... and an unknown name in it is an error at the literal, whether or not
// the sequence is ever used.
constexpr auto bad = ^^{ ${no_such_name} };   // expected-error {{}}

// An empty ${} has no expression.
constexpr auto empty_interp = ^^{ ${} };      // expected-error {{}}
