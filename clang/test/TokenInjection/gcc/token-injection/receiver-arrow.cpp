// Converted from gcc/testsuite/g++.dg/token-injection/receiver-arrow.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify %s
// P4380R1 §3.10, project form (receiver macro) — expr->name!(...): the receiver is the tokens left of the arrow; the macro decides whether to dereference
// PROJECT DESIGN (milestones-r1.md M7): "with `->` the receiver is still the
// tokens left of the arrow, and the macro itself decides whether to
// dereference; whether the macro needs to be able to tell `.` from `->` is
// undecided".
// Decided (main session default, 2026-12-01): both forms pass the tokens
// left of the operator; std::meta::macro_receiver_is_arrow() tells which
// was written.

#include <memory>
#include <meta>

using seq = std::meta::token_sequence;

struct S { int v; };
constexpr S s{7};
constexpr const S* p = &s;

consteval auto recv_is(seq receiver, seq args) -> seq {
  return receiver == args ? ^^{ true } : ^^{ false };
} consteval recv_is!(this auto&&, ...) = recv_is;
// Both forms deliver the same tokens.
static_assert(p->recv_is!(p));
static_assert(p.recv_is!(p));
static_assert(s.recv_is!(s));
static_assert(s->recv_is!(s));                  // not checked against the type: S has no operator->

// A macro written for the dot form only.
consteval auto v_dot(seq receiver, seq) -> seq { return ^^{ (\(receiver)).v }; } consteval v_dot!(this auto&&, ...) = v_dot;
static_assert(s.v_dot!() == 7);
static_assert((*p).v_dot!() == 7);
constexpr int e1 = p->v_dot!();                 // expands to (p).v

// A macro written for the arrow form only.
consteval auto v_arrow(seq receiver, seq) -> seq { return ^^{ (\(receiver))->v }; } consteval v_arrow!(this auto&&, ...) = v_arrow;
static_assert(p->v_arrow!() == 7);
static_assert(p.v_arrow!() == 7);               // same tokens, same expansion
constexpr int e2 = s.v_arrow!();

// A macro for both: the expansion chooses.
template <class T> constexpr decltype(auto) target(T& t) { return (t); }
template <class T> constexpr decltype(auto) target(T* t) { return (*t); }
template <class T> requires requires (T& t) { t.operator->(); }
constexpr decltype(auto) target(T& t) { return (*t); }
consteval auto v_any(seq receiver, seq) -> seq { return ^^{ ::target(\(receiver)).v }; } consteval v_any!(this auto&&, ...) = v_any;
static_assert(s.v_any!() == 7);
static_assert(p->v_any!() == 7);

// Smart pointers: an overloaded operator-> is not applied by the compiler;
// the macro sees the smart pointer's tokens.
int through_unique() {
  auto u = std::make_unique<S>(S{9});
  return u->v_any!() + u->v_arrow!();
}

// Chains.
struct Node { int v; const Node* next; };
constexpr Node n2{2, nullptr}, n1{1, &n2};
static_assert(n1.next->v_arrow!() == 2);
static_assert(n1.next->recv_is!(n1.next));

// `.*` and `->*` are not receiver forms.
consteval auto id(seq receiver, seq) -> seq { return receiver; } consteval id!(...) = id;
constexpr int e3 = s.*id!();
constexpr int e4 = p->*id!();

// std::meta::macro_receiver_is_arrow(): how the call being expanded was
// written.  Spelling only: the receiver's type is not looked at.
consteval auto is_arrow(seq, seq) -> seq {
  return std::meta::macro_receiver_is_arrow() ? ^^{ true } : ^^{ false };
} consteval is_arrow!(...) = is_arrow; consteval is_arrow!(this auto&&, ...) = is_arrow;
static_assert(p->is_arrow!());
static_assert(!s.is_arrow!());
static_assert(!is_arrow!());                    // no receiver
static_assert(s->is_arrow!());
static_assert(!p.is_arrow!());

// A macro for both forms that asks.
consteval auto v_auto(seq receiver, seq) -> seq {
  return std::meta::macro_receiver_is_arrow() ? ^^{ (\(receiver))->v } : ^^{ (\(receiver)).v };
} consteval v_auto!(this auto&&, ...) = v_auto;
static_assert(s.v_auto!() == 7 && p->v_auto!() == 7 && n1.next->v_auto!() == 2);

// In a default argument, evaluated at the expansion.
consteval auto arrow_default(seq, seq, bool arrow = std::meta::macro_receiver_is_arrow()) -> seq {
  return arrow ? ^^{ 1 } : ^^{ 0 };
} consteval arrow_default!(...) = arrow_default; consteval arrow_default!(this auto&&, ...) = arrow_default;
static_assert(p->arrow_default!() == 1 && s.arrow_default!() == 0 && arrow_default!() == 0);

// The innermost expansion counts: the call in the expansion is written
// with a dot.
consteval auto outer(seq receiver, seq) -> seq { return ^^{ (\(receiver)).is_arrow!() }; } consteval outer!(this auto&&, ...) = outer;
static_assert(!p->outer!());

// Outside of a macro expansion.
constexpr bool e5 = std::meta::macro_receiver_is_arrow();

// expected-note@35 {{in expansion of macro 'v_dot'}}
// clang: Clang's wording; an error in the expansion is reported at the call.
// expected-error@35 {{member reference type 'const S *const' is a pointer; did you mean to use '->'?}}
// expected-note@41 {{in expansion of macro 'v_arrow'}}
// clang: Clang's wording; an error in the expansion is reported at the call.
// expected-error@41 {{member reference type 'const S' is not a pointer; did you mean to use '.'?}}
// clang: Clang's wording.
// expected-error@67 {{expected expression}}
// expected-error@68 {{expected expression}}
// clang: not a constant expression; the reason is a note.
// expected-error@99 {{constexpr variable 'e5' must be initialized by a constant expression}}
// expected-note@*:* {{'std::meta::macro_receiver_is_arrow' not evaluated in the expansion of a macro call}}
// expected-note@99 {{in call to 'macro_receiver_is_arrow()'}}
