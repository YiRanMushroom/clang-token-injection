// Errors in token sequence literals and their interpolations (T1-LIT).
//
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fcxx-exceptions -fexperimental-new-constant-interpreter -fsyntax-only -verify -verify-ignore-unexpected=note %s

#include <meta>

using namespace std::meta;

constexpr info v = reflect_constant(1);

// A backslash starts an interpolator, nothing else.
constexpr auto b1 = ^^{ \x };        // expected-error {{expected '(' after '\' in a token sequence literal}}
constexpr auto b2 = ^^{ a \ };       // expected-error {{expected '(' after '\' in a token sequence literal}}
// \tokens(...) and \id(...) are not interpolators: write \(s) and \(id(...)).
constexpr auto b3 = ^^{ \tokens(^^{ a }) }; // expected-error {{expected '(' after '\' in a token sequence literal}}
constexpr auto b4 = ^^{ \id("x") };       // expected-error {{expected '(' after '\' in a token sequence literal}}

// '$' is no interpolator (spec 1.3).
constexpr auto d1 = ^^{ $nosuch ${v} };
constexpr auto d2 = ^^{ \$v };       // expected-error {{expected '(' after '\' in a token sequence literal}}

// One expression.
constexpr auto c1 = ^^{ \(v, v) };   // expected-error {{parenthesize a comma expression}}

// Levels.
constexpr auto l1 = ^^{ \^(v) };     // expected-error {{this interpolator belongs to the literal 1 level outward, but only 0 literals enclose the one it is in}}
constexpr auto l2 = ^^{ ^^{ \^^(v) } }; // expected-error {{this interpolator belongs to the literal 2 levels outward, but only 1 literal encloses the one it is in}}
// expected-note@-1 {{each '^' after the backslash goes one literal outward}}
// The operand of an interpolator of no enclosing literal is parsed, but not
// interpolated: no second error for an int.
constexpr int iv = 1;
constexpr auto l4 = ^^{ \^(iv) };    // expected-error {{this interpolator belongs to the literal 1 level outward, but only 0 literals enclose the one it is in}}
consteval token_sequence l3() {
  return ^^{ ^^{ \^(nosuch) } };     // expected-error {{use of undeclared identifier 'nosuch'}}
  // expected-note@-1 {{if a name is not found, the tokens may have been put into a further token sequence literal}}
}

// Packs.
consteval auto p1(int x) {
  return ^^{ \(x...) };              // expected-error {{pack expansion does not contain any unexpanded parameter packs}}
}
template <int... Is> consteval auto p2() {
  return ^^{ \(1; ^^{ + }) };        // expected-error {{a separator after ';' needs a pack expansion '...' before it}}
}
template <int... Is> consteval auto p3() {
  return ^^{ \(Is...; ^^{ + }; ^^{ - }) }; // expected-error {{an interpolation has at most one separator}}
}
template <int... Is> consteval auto p4() {
  return ^^{ \(Is) };                // expected-error {{expression contains unexpanded parameter pack 'Is'}}
}

// Operands that are no token sequence, token or reflection (GCC 70a151375c7).
struct A {};
constexpr auto t1 = ^^{ \(A{}) };    // expected-error {{'\( )' takes a token sequence, a token or a reflection, not a value of type 'A'}}
constexpr auto t2 = ^^{ \(1) };      // expected-error {{not a value of type 'int'}}
constexpr auto t3 = ^^{ \("s") };    // expected-error {{not a value of type 'const char[2]'}}

// The literal ends at the first unmatched '}'.
constexpr auto e1 = ^^{ a } b };     // expected-error {{expected ';' after top level declarator}} \
                                     // expected-error {{extraneous closing brace ('}')}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fcxx-exceptions -fexperimental-new-constant-interpreter -fsyntax-only -verify -verify-ignore-unexpected=note %s
