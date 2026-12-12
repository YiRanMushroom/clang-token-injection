// recon/spec/behavior.md 3.7, example 6: operators in a template: macros at the definition, functions at the definition, functions from the instantiation.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

struct W { int v; };
consteval seq add_w(seq l, seq r) { return ^^{ W{ (\(l)).v + (\(r)).v + 1000 } }; }   // added: the implementation
consteval operator+(W, W) = add_w;       // before the template

template <class T>
constexpr T sum(T a, T b) { return a + b; }     // changed for the check: constexpr

static_assert(sum(W{1}, W{2}).v == 1003);     // the macro
static_assert(sum(1, 2) == 3);                // the macro does not accept int: the built-in +

// Added: the three steps.
struct X { int v; };
struct Y { int v; };
struct Z { int v; };
constexpr Z operator+(Z a, Z b) { return Z{a.v + b.v}; }   // a function at the definition
template <class T> constexpr T sum2(T a, T b) { return a + b; }
consteval seq add_any(seq l, seq) { return ^^{ decltype(\(l)){ 7 } }; }
consteval operator+(Z, Z) = add_any;                       // a macro after the template: not used for Z
consteval operator+(X, X) = add_any;                       // only a macro, after the template: never found
constexpr Y operator+(Y a, Y b) { return Y{a.v + b.v}; }   // only a function, after: found from the instantiation
static_assert(sum2(Z{1}, Z{2}).v == 3);
static_assert(sum2(Y{1}, Y{2}).v == 3);
constexpr X x = sum2(X{1}, X{2});   // expected-error {{must be initialized by a constant expression}} expected-error@-7 {{invalid operands to binary expression}}
static_assert((X{1} + X{2}).v == 7 && (Z{1} + Z{2}).v == 7);   // not in a template: the macro
