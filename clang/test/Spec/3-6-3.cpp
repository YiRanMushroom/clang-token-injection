// recon/spec/behavior.md 3.6, example 3: ... is allowed for [] and (): the right operand is what stands between the brackets.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: W and w1 of example 1 (w1 constexpr), and index_w, whose result
// tells whether its operands are the tokens the comment gives.
struct W { int v; };
constexpr W w1{1};
consteval seq index_w(seq left, seq right) {
  return left == ^^{ w1 } && right == ^^{ from 1 to 3 } ? ^^{ W{ 13 } } : ^^{ W{ 0 } };
}

consteval operator[](W, ...) = index_w;
// Changed for the check: constexpr.
constexpr W w4 = w1[from 1 to 3];      // left = `w1`, right = `from 1 to 3`
static_assert(w4.v == 13);

// Added (prose after example 3): the result is one operand, in a template and outside one.
struct V { int v; };
consteval seq inc_v(seq r, seq) { return ^^{ \(r).v + 1 }; }
consteval operator++(V, int) = inc_v;
constexpr V a{5};
static_assert(a++ * 2 == 12);                          // (a.v + 1) * 2
template <class T> constexpr int twice_inc(T t) { return t++ * 2; }
static_assert(twice_inc(a) == 12);                     // the same in a template
