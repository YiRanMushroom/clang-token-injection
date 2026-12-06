// Converted from gcc/testsuite/g++.dg/token-injection/interp-levels.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Multi-level interpolation (project rule, 2026-12-02): inside nested
// token sequence literals \(e) belongs to the innermost literal, \^(e) to
// the next one outward, \^^(e) to the one after that ('^' counts one,
// '^^' two).  Evaluating a literal fills its own interpolators and leaves
// the others as tokens; the levels are counted where the tokens are
// finally parsed.
#include <meta>
using seq = std::meta::token_sequence;

// def_adder!(name, k) defines a macro name!(x) that expands to (x + k).
// \(x) is the generated macro's; \^(k) is def_adder's.
consteval seq def_adder(seq, seq args) {
  auto parts = std::meta::split_commas(args);
  seq name = parts[0], k = parts[1];
  return ^^{
    consteval seq \(name)(seq, seq x) {
      return ^^{ ((\(x)) + \^(k)) };
    } consteval \(name)!(...) = \(name);
  };
} consteval def_adder!(...) = def_adder;
def_adder!(add5, 5)
def_adder!(add9, 4 + 5)
static_assert(add5!(1) == 6);
static_assert(add9!(1) * 2 == 20);

// def_maker!(maker, base) defines a macro maker!(name, k) that defines a
// macro name!(x) expanding to (x + k + base): three literals.
consteval seq def_maker(seq, seq args) {
  auto parts = std::meta::split_commas(args);
  seq maker = parts[0], base = parts[1];
  return ^^{
    consteval seq \(maker)(seq, seq a) {
      auto p = std::meta::split_commas(a);
      return ^^{
	consteval seq \(p[0])(seq, seq x) {
	  return ^^{ ((\(x)) + \^(p[1]) + \^^(base)) };
	} consteval \(p[0])!(...) = \(p[0]);
      };
    } consteval \(maker)!(...) = \(maker);
  };
} consteval def_maker!(...) = def_maker;
def_maker!(make_adder, 100)
make_adder!(add7, 7)
make_adder!(add8, 8)
static_assert(add7!(1) == 108);
static_assert(add8!(1) == 109);

// \^^^( ) is three levels ('^^' then '^'); a value is interpolated like
// with \( ).
consteval seq three(int v) {
  return ^^{ ^^{ ^^{ ^^{ \^^^(std::meta::reflect_constant(v)) } } } };
}
static_assert(three(4).size() == 10);
consteval seq two(int v) {
  return ^^{ ^^{ ^^{ \^^(std::meta::reflect_constant(v)) \^(w) \(u) } } };
}
static_assert(two(4).size() == 16);

// The other spellings take a level too.
consteval seq spell(seq t) {
  return ^^{ ^^{ \^tokens(t) + \^id("a", 1) } };
}
static_assert(spell(^^{ x }) == ^^{ ^^{ x + a1 } });

// $name and ${e} are always the innermost literal's.
constexpr int n = 3;
consteval seq inner_dollar() { return ^^{ ^^{ $n ${n} \$n } }; }
static_assert(inner_dollar().size() == 10);

// A level in the literal where it is written directly counts from there.
consteval seq direct(int v) {
  seq in = ^^{ [ \(std::meta::reflect_constant(v)) ] };
  return ^^{ ^^{ \^(in) } };
}
static_assert(direct(2).size() == 6);
