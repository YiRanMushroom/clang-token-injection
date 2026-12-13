// recon/spec/behavior.md 1.3a, example 1: nested literals: \^( ) belongs to the literal one level further out.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

// make_maker builds the tokens of ANOTHER consteval function, which contains its own literal.
consteval seq make_maker(seq field) {
  return ^^{
    consteval seq getter(seq name) {
      return ^^{ int \(name)() { return \^(field); } };
    }           //    ^^^^^^^ filled in LATER, when getter runs      ^^^^^^^^^ filled in NOW, by make_maker
  };
}
static_assert(make_maker(^^{ m_x }) ==
  ^^{ consteval seq getter(seq name) { return ^^{ int \(name)() { return m_x; } }; } });   // OK

consteval seq three(seq v) { return ^^{ ^^{ ^^{ \(a) \^(b) \^^(v) } } }; }
static_assert(three(^^{ V }) == ^^{ ^^{ ^^{ \(a) \^(b) V } } });   // OK: only this level's operand is filled in;
                                                                   //   the others stay, levels unchanged
constexpr seq bad = ^^{ \^(x) };          // expected-error {{}}
                                          //   (the message says how many levels are needed and how many exist)
