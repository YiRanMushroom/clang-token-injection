// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 3.6: operator macros.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

struct W { int v; };
consteval seq add_w(seq left, seq right) { return ^^{ W{ (\(left)).v + (\(right)).v } }; }
consteval operator+(W, W) = add_w;

W w1{1}, w2{2};
W w3 = w1 + w2;
int i = 1 + 2;
constexpr W cw1{1}, cw2{2};
static_assert((cw1 + cw2).v == 3);

// The operands arrive as tokens: nothing is evaluated first.
consteval seq show_left(seq left, seq) { return ^^{ \(str_lit(display_string_of(left))) }; }
struct T { };
consteval operator-(T, T) = show_left;
T t1, t2;
static_assert((t1 - t2)[0] == 't');

// && and || can short-circuit.
struct B { bool b; };
consteval seq and_b(seq l, seq r) { return ^^{ ((\(l)).b && (\(r)).b) }; }
consteval operator&&(B, B) = and_b;
constexpr B yes{true}, no{false};
static_assert(!(no && yes));

// Unary: the operand and nothing.
consteval seq neg_w(seq operand, seq rest) { return ^^{ W{ -(\(operand)).v } }; }
consteval operator-(W) = neg_w;
static_assert((-cw1).v == -1);

// Postfix ++.
struct C { int n; };
consteval seq inc_c(seq operand, seq) { return ^^{ (\(operand)).n += 10 }; }
consteval operator++(C&, int) = inc_c;
constexpr int post() { C c{1}; c++; return c.n; }
static_assert(post() == 11);

// Compound assignment.
consteval seq addeq_w(seq l, seq r) { return ^^{ (\(l)).v += (\(r)).v * 100 }; }
consteval operator+=(W&, W) = addeq_w;
constexpr int compound() { W a{1}; a += W{2}; return a.v; }
static_assert(compound() == 201);

// [] with '...': what stands between the brackets.
consteval seq index_w(seq obj, seq inside) { return ^^{ (\(obj)).v + sizeof(\(str_lit(display_string_of(inside)))) - 1 }; }
consteval operator[](W, ...) = index_w;
static_assert(cw1[from 1 to 3] == 1 + sizeof("from 1 to 3") - 1);

// () with '...'.
consteval seq call_w(seq obj, seq inside) { return ^^{ (\(obj)).v * 7 }; }
consteval operator()(W, ...) = call_w;
static_assert(cw2(any thing) == 14);

// The comma.
consteval seq comma_w(seq l, seq r) { return ^^{ W{ (\(l)).v * 10 + (\(r)).v } }; }
consteval operator,(W, W) = comma_w;
static_assert((cw1, cw2).v == 12);

// Never for built-in types alone; '...' only for [] and ().
consteval operator+(int, int) = add_w;   // expected-error {{}}
consteval operator+(W, ...) = add_w;     // expected-error {{}}
consteval operator->(W) = add_w;         // expected-error {{}}

// Not accepted: the expression means what it means without macros.
struct V { int v; };
constexpr V operator*(V a, V b) { return V{a.v * b.v}; }
consteval seq mul_v(seq l, seq r) { return ^^{ V{ 0 } }; }
consteval operator*(V, int) = mul_v;
static_assert((V{2} * V{3}).v == 6);
static_assert((V{2} * 3).v == 0);

// In a fold expression each step selects separately.
template <class... Ts> constexpr W sum(Ts... ts) { return (ts + ...); }
static_assert(sum(W{1}, W{2}, W{3}).v == 6);

// Operators in the inserted tokens can select operator macros again.
consteval seq twice_w(seq l, seq r) { return ^^{ (\(l)) + (\(l)) }; }
struct D { W w; };
consteval operator*(W, D) = twice_w;
static_assert((cw1 * D{}).v == 2);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
