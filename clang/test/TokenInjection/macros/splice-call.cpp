// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify -fti-splice-stress %s

// Splice macro calls [: M :]!(...), expr.[: M :]!(...), expr->[: M :]!(...)
// (T2-SPLICEMAC, GCC round 3, macro-call-splice.C): M is a reflection of a
// raw-token macro (or of the implementation of an expression macro), called
// on the tokens; no lookup and no overload resolution.

#include <meta>

using seq = std::meta::token_sequence;

consteval seq twice(seq, seq a) { return ^^{ ((\(a)) * 2) }; }
consteval seq getv(seq r, seq) { return ^^{ (\(r)).v }; }
consteval seq getp(seq r, seq) { return ^^{ (\(r))->v }; }
consteval seq setv(seq r, seq a) { return ^^{ (\(r)).v = \(a); }; }
consteval seq add_impl(seq, seq a) { return ^^{ (\(a) + 100) }; }
consteval add!(int) = add_impl;
consteval seq id(seq, seq a) { return a; }
struct S { int v; };

// Not dependent: resolved at once; all three brackets.
constexpr std::meta::info M = ^^twice;
static_assert([:M:]!(21) == 42);
static_assert([:^^twice:]![1 + 1] == 4);
static_assert([: ^^twice :]!{3} == 6);
// Spliced like any macro call: not one expression.
static_assert([:^^id:]!(1 +) 2 == 3);
// Receivers.
constexpr S s{5};
static_assert(s.[:^^getv:]!() == 5);
static_assert((&s)->[:^^getp:]!() == 5);
// The reflection of an expression macro is its implementation, called on
// the tokens (no selection by type).
static_assert([:^^add:]!(1) == 101);
// Declaration position.
[:^^id:]!(constexpr int g1 = 7;)
static_assert(g1 == 7);

// In templated functions the call waits in its deferred region.
template <std::meta::info F> constexpr int f1(int x) { return [:F:]!(x); }
template <std::meta::info F> struct H {
  constexpr int g(S t) { return t.[:F:]!(); }
};
consteval seq stmt9(seq, seq a) { return ^^{ \(a).v = 9; }; }
template <std::meta::info F> constexpr int f2(S t) { [:F:]!(t); return t.v; }
static_assert(f1<^^twice>(4) == 8);
static_assert(H<^^getv>{}.g(S{7}) == 7);
static_assert(f2<^^stmt9>(S{1}) == 9);

// Statement position with a receiver.
constexpr int stmt() {
  int k = 3;
  S u{2};
  u.[:^^setv:]!(k + 1);
  return u.v;
}
static_assert(stmt() == 4);

// '!' after a splice that is not followed by a bracket keeps its meaning.
constexpr std::meta::info B = ^^s;
static_assert(!([:B:].v != 5));
static_assert(![:^^s:].v == false);
constexpr bool t1 = [:B:].v != 4;
static_assert(t1);

// Errors: the splice must designate a raw-token macro.
int plain(int); // expected-note {{declared here}}
int e1 = [:^^S:]!();        // expected-error {{'[:^^S:]' is not a macro}}
int e2 = [:^^plain:]!(1);   // expected-error {{'[:^^plain:]' is not a macro}}
// A dependent splice outside a deferred region waits for the instantiation
// as one expression (GCC round 3, rule R1; T3-DEPMAC).
template <std::meta::info F> constexpr int vt = [:F:]!(3);
static_assert(vt<^^twice> == 6);
// Receiver calls outside a deferred region: a dependent splice or a receiver
// of a dependent type waits as well, the receiver kept as written.
template <class T> constexpr T dobj{6};
template <std::meta::info F, class T> constexpr int rv1 = dobj<T>.[:F:]!();
static_assert(rv1<^^getv, S> == 6);
template <class T> constexpr int rv2 = dobj<T>.getv!();
static_assert(rv2<S> == 6);
template <class T> constexpr int rv3 = (&dobj<T>)->getp!();
static_assert(rv3<S> == 6);
template <class T> struct DR {
  T t{8};
  int d = t.getv!();
  int e = this->t.[:^^getv:]!();
};
static_assert(DR<S>{}.d == 8 && DR<S>{}.e == 8);

// A waiting call in the declared type of a function template: the type of
// the specialization is that of the expansion (its arguments are known,
// although the type is substituted in the context of the template).
template <class T> auto fw(T t) -> decltype(t.getv!());
template <class T> auto fw(T t) -> decltype(t.getv!()) { return t.v; }
static_assert(__is_same(decltype(fw(S{})), int));
