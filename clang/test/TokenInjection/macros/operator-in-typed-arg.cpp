// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// An operator macro call (3.6) that is a whole argument of a typed macro
// call (3.4) chooses the typed macro as the same call in parentheses does
// (FIX-MACRO-OPERATOR-IN-TYPED-ARG): its last operand ends where the
// argument does.

// expected-no-diagnostics
#include <meta>
struct W { int v; };
namespace helper {
constexpr W first_of(W x, int) { return x; }
constexpr W second_of(int, W x) { return x; }
}
using seq = std::meta::token_sequence;

consteval seq add_w(seq l, seq r) { return ^^{ W{ (\(l)).v + (\(r)).v } }; }
consteval operator+(W, W) = add_w;
consteval seq neg_w(seq o, seq) { return ^^{ W{ -(\(o)).v } }; }
consteval operator-(W) = neg_w;
consteval seq idf(seq, seq a) { return ^^{ (\(a)) }; }
consteval id!(W) = idf;
consteval seq first(seq, seq a) { return ^^{ (helper::first_of(\(a))) }; }
consteval seq second(seq, seq a) { return ^^{ (helper::second_of(\(a))) }; }
consteval pick!(W, int) = first;
consteval pick!(int, W) = second;
constexpr W w{1};

static_assert(id!(w + w).v == 2 && id!((w + w)).v == 2);
static_assert(id!(w + w + w).v == 3);
static_assert(id!(-w).v == -1 && id!(w + -w).v == 0);
static_assert(pick!(w + w, 0).v == 2 && pick!(0, w + w).v == 2);

// Nested, typed around operator around typed: linear (spec 0.1).
static_assert((id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(id!(w + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w) + w)).v == 31);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s
