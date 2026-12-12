// recon/spec/behavior.md 3.6, example 1: an operator macro: the call is the ordinary operator expression; never for built-in types alone.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

struct W { int v; };
consteval seq add_w(seq left, seq right) { return ^^{ W{ (\(left)).v + (\(right)).v } }; }
consteval operator+(W, W) = add_w;

// Changed for the check: constexpr.
constexpr W w1{1}, w2{2};
constexpr W w3 = w1 + w2;          // left = `w1`, right = `w2`;  reads as  W{ (w1).v + (w2).v }
constexpr int i = 1 + 2;           // never a macro
static_assert(w3.v == 3 && w3.v == W{ (w1).v + (w2).v }.v);
static_assert(i == 3);

// Added: an operator macro that compares the operands it gets with the
// tokens the comment gives.
consteval seq sub_w(seq left, seq right) { return left == ^^{ w1 } && right == ^^{ w2 } ? ^^{ 1 } : ^^{ 0 }; }
consteval operator-(W, W) = sub_w;
static_assert((w1 - w2) == 1);
