// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
//
// The tokens an operator macro returns are parsed on their own, as exactly
// one expression, which stands as one operand as if in parentheses. Tokens
// that are an expression only with parentheses pasted around them are not.
#include <meta>
using seq = std::meta::token_sequence;

struct W { int v; };
consteval seq add_impl(seq l, seq r) { return ^^{ W{(\(l)).v + (\(r)).v} }; }
consteval operator+(W, W) = add_impl;
consteval seq inc_impl(seq r, seq) { return ^^{ \(r).v + 1 }; }
consteval operator++(W, int) = inc_impl;
consteval seq neg_impl(seq r, seq) { return ^^{ 0 - \(r).v }; }
consteval operator-(W) = neg_impl;

constexpr W a{3};
// The operators around the expression apply to the whole of it.
static_assert(a++ * 2 == 8);
static_assert(-a * 2 == -6);
static_assert((W{1} + W{2}).v * 5 == 15);
// An operator around it receives it as its operand.
static_assert((W{1} + W{2} + W{3}).v == 6);
static_assert((W{1} + (W{2} + W{3})).v == 6);
static_assert(sizeof(a++) == sizeof(int));
template <class T> constexpr int twice(T t) { return t++ * 2; }
static_assert(twice(W{4}) == 10);

struct Trick { int v; };
consteval seq trick_impl(seq, seq) { return std::meta::tokenize("1) + (2"); }
consteval operator+(Trick, Trick) = trick_impl;
constexpr int t1 = (Trick{1} + Trick{2}) * 5; // expected-error {{the expansion of operator macro 'operator+' is not one expression}}

struct Escape { int v; };
consteval seq escape_impl(seq, seq) { return std::meta::tokenize("1); constexpr int zz = (2"); }
consteval operator+(Escape, Escape) = escape_impl;
constexpr int t2 = Escape{1} + Escape{2}; // expected-error {{the expansion of operator macro 'operator+' is not one expression}}
int use_zz = zz; // expected-error {{use of undeclared identifier 'zz'}}

struct Two { int v; };
consteval seq two_impl(seq, seq) { return ^^{ 1 2 }; }
consteval operator+(Two, Two) = two_impl;
constexpr int t3 = Two{1} + Two{2}; // expected-error {{the expansion of operator macro 'operator+' is not one expression}}

struct None { int v; };
consteval seq none_impl(seq, seq) { return ^^{ }; }
consteval operator-(None) = none_impl;
constexpr None n{1};
int t4 = -n; // expected-error {{the expansion of operator macro 'operator-' is not one expression}}

// A type is not an expression: the operator is not a cast.
struct Type { int v; };
consteval seq type_impl(seq, seq) { return ^^{ int }; }
consteval operator-(Type) = type_impl;
constexpr Type ty{1};
constexpr int five = 5;
constexpr const int *p = &five;
constexpr int t5 = -ty * p; // expected-error {{expected '(' for function-style cast or type construction}} \
                            // expected-note {{in expansion of operator macro 'operator-'}}

// The same where the operands depend on a template parameter.
template <class T> constexpr int add(T t) { return (t + t) * 5; } // expected-error 2 {{the expansion of operator macro 'operator+' is not one expression}}
int t6 = add(Trick{1}); // expected-note {{in instantiation of function template specialization 'add<Trick>' requested here}}
int t7 = add(Two{1}); // expected-note {{in instantiation of function template specialization 'add<Two>' requested here}}
template <class T> constexpr int neg(T t) { return -t; } // expected-error {{the expansion of operator macro 'operator-' is not one expression}}
int t8 = neg(None{1}); // expected-note {{in instantiation of function template specialization 'neg<None>' requested here}}
