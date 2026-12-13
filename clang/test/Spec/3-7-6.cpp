// recon/spec/behavior.md 3.7, example 6: operators in a template: at the instantiation, the choice of 3.6 with the
// actual types: operator macros (visible at the definition and found through the operand types) together; if none
// accepts the operands, operator functions and the built-in meaning by standard lookup, one overload set.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;
// expected-no-diagnostics

struct W { int v; };
consteval seq add_w(seq l, seq r) { return ^^{ W{ (\(l)).v + (\(r)).v + 1000 } }; }   // added: the implementation
consteval operator+(W, W) = add_w;       // before the template

template <class T>
constexpr T sum(T a, T b) { return a + b; }     // changed for the check: constexpr

static_assert(sum(W{1}, W{2}).v == 1003);     // the macro
static_assert(sum(1, 2) == 3);                // the macro does not accept int: the built-in +

struct B { };
constexpr int operator+(B, B) { return 1; }                           // changed for the check: constexpr
template <class T> constexpr int add(T a, T b) { return a + b; }      // changed for the check: constexpr
struct D : B { friend constexpr int operator+(D, D) { return 2; } };   // changed for the check: constexpr
constexpr int r = add(D{}, D{});   // 2, as in standard C++: both operator+ are candidates, the friend is better
static_assert(r == 2);

// Added: declared after the template, found through the operand types: a macro is chosen before a function.
struct X { int v; };
struct Y { int v; };
struct Z { int v; };
constexpr Z operator+(Z a, Z b) { return Z{a.v + b.v}; }   // a function visible at the definition
template <class T> constexpr T sum2(T a, T b) { return a + b; }
consteval seq add_any(seq l, seq) { return ^^{ decltype(\(l)){ 7 } }; }
consteval operator+(Z, Z) = add_any;                       // a macro after the template: chosen for Z
consteval operator+(X, X) = add_any;                       // only a macro, after: chosen for X
constexpr Y operator+(Y a, Y b) { return Y{a.v + b.v}; }   // only a function, after: chosen for Y
static_assert(sum2(Z{1}, Z{2}).v == 7);
static_assert(sum2(Y{1}, Y{2}).v == 3);
static_assert(sum2(X{1}, X{2}).v == 7);
static_assert((X{1} + X{2}).v == 7 && (Z{1} + Z{2}).v == 7);   // the same outside a template
