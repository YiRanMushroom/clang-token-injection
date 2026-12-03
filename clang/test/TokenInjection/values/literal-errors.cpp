// Errors in token sequence literals and their interpolations (T1-LIT).
//
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fcxx-exceptions -fexperimental-new-constant-interpreter -fsyntax-only -verify -verify-ignore-unexpected=note %s

#include <meta>

using namespace std::meta;

constexpr int v = 1;

// A backslash starts an interpolator, nothing else.
constexpr auto b1 = ^^{ \x };        // expected-error {{expected '(', 'tokens(', 'id(' or '$' after '\' in a token sequence literal}}
constexpr auto b2 = ^^{ a \ };       // expected-error {{expected '(', 'tokens(', 'id(' or '$' after '\' in a token sequence literal}}
constexpr auto b3 = ^^{ \tokens v }; // expected-error {{expected '(', 'tokens(', 'id(' or '$' after '\' in a token sequence literal}}
constexpr auto b4 = ^^{ \id };       // expected-error {{expected '(', 'tokens(', 'id(' or '$' after '\' in a token sequence literal}}
constexpr auto b5 = ^^{ \id() };     // expected-error {{'\id' needs at least one argument, a string first}}

// '$' needs an identifier or '{' right after it.
constexpr auto d1 = ^^{ $ };         // expected-error {{expected an identifier after '$'}}
constexpr auto d2 = ^^{ $ {v} };     // expected-error {{expected an identifier after '$'}}
constexpr auto d3 = ^^{ $$v };       // expected-error {{expected an identifier after '$'}}
constexpr auto d4 = ^^{ $1 };        // expected-error {{expected an identifier after '$'}}
constexpr auto d5 = ^^{ $int };      // expected-error {{expected an identifier after '$'}}
constexpr auto d6 = ^^{ $nosuch };   // expected-error {{use of undeclared identifier 'nosuch'}}
constexpr auto d7 = ^^{ ${} };       // expected-error {{expected expression}}

// Levels.
constexpr auto l1 = ^^{ \^(v) };     // expected-error {{this interpolator belongs to the literal 1 level outward, but only 0 literals enclose the one it is in}}
constexpr auto l2 = ^^{ ^^{ \^^(v) } }; // expected-error {{this interpolator belongs to the literal 2 levels outward, but only 1 literal encloses the one it is in}}
// expected-note@-1 {{each '^' after the backslash goes one literal outward}}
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

// Values that cannot become tokens.
struct A {};
constexpr auto t1 = ^^{ \(A{}) };    // expected-error {{constexpr variable 't1' must be initialized by a constant expression}} \
                                     // expected-error {{call to consteval function 'std::meta::__tokens_literal' is not a constant expression}}
// expected-note@*:* {{'A' cannot become a token}}

// The literal ends at the first unmatched '}'.
constexpr auto e1 = ^^{ a } b };     // expected-error {{expected ';' after top level declarator}} \
                                     // expected-error {{extraneous closing brace ('}')}}
