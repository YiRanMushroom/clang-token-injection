// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-path-selection.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Project design (milestones-r1.md M8): which kind of macro `name!(...)` and `obj.name!(...)` is.  Decided by name lookup alone (open decision, see IMPLEMENTATION_NOTES.md M8)
//
//   name!(...)      lookup of `name` finds functions and one of them is
//                   annotated macro_expr: expression macro.  Finds anything
//                   else: raw-token macro (M4).  Finds nothing (unqualified):
//                   expression macro, argument-dependent lookup may find it.
//   obj.name!(...)  (user decision 2026-12-01, receiver-member-first.C)
//                   the class of obj has a member `name`: expression macro
//                   selected as obj.name(...).  Otherwise unqualified lookup
//                   of `name` finds functions none of which is annotated:
//                   raw-token macro with a receiver (M7).  Otherwise:
//                   expression macro selected as name(obj, ...).
//
// The drafts chose by "do the arguments parse as expressions"; that is not
// done: an expression macro's arguments must be expressions.

#include <meta>

using seq = std::meta::token_sequence;

consteval auto raw_count(seq, seq args) -> seq { return ^^{ \(args.size()) }; }
consteval auto id_impl(seq, seq args) -> seq { return args; }
[[=std::meta::macro_expr(^^id_impl)]] decltype(auto) expr_id(int) = default;

// A raw-token macro takes anything; an expression macro needs expressions.
static_assert(raw_count!(int + const 3) == 4);
constexpr int e1 = expr_id!(int + const 3);

// One overload set with a raw-token function and an annotated declaration:
// an annotated declaration is found, so every `both!` is an expression
// macro call.
consteval auto both(seq, seq) -> seq { return ^^{ 100 }; }
[[=std::meta::macro_expr(^^id_impl)]] decltype(auto) both(int) = default;
static_assert(both!(5) == 5);
constexpr int e2 = both!(int);                  // no fallback to the raw-token function
constexpr int e3 = both!("text");               // no viable declaration, no fallback
constexpr int e4 = both!(^^{ a }, ^^{ b });     // selects the unannotated function
// The raw-token function is still an ordinary function.
static_assert(both(^^{ }, ^^{ }) == ^^{ 100 });

// Lookup decides per call, at the point of use.
consteval auto late(seq, seq args) -> seq { return ^^{ \(args.size()) }; }
static_assert(late!(1 + 2) == 3);               // raw: three tokens
consteval auto late_impl(seq, seq args) -> seq { return ^^{ (\(args)) * 3 }; }
[[=std::meta::macro_expr(^^late_impl)]] decltype(auto) late(int) = default;
static_assert(late!(1 + 2) == 9);               // an annotated `late` is now found

// A raw-token macro in an inner scope hides an annotated declaration.
namespace inner {
  consteval auto expr_id(seq, seq) -> seq { return ^^{ -1 }; }
  static_assert(expr_id!(7) == -1);
  static_assert(::expr_id!(7) == 7);
}

// Receiver form.
consteval auto val(seq receiver, seq) -> seq { return ^^{ ((\(receiver)).v + 1000) }; }
consteval auto member_val_impl(seq receiver, seq) -> seq { return ^^{ (\(receiver)).v }; }
struct S {
  int v;
  [[=std::meta::macro_expr(^^member_val_impl)]] friend decltype(auto) val(const S&) = default;
  [[=std::meta::macro_expr(^^member_val_impl)]] friend decltype(auto) only_member(const S&) = default;
};
struct S2 { int v; };
constexpr S s{1};
static_assert(s.val!() == 1);                   // the member comes first, not the visible raw-token macro
static_assert(S2{1}.val!() == 1001);            // no such member: the raw-token macro
static_assert(s.only_member!() == 1);           // no raw-token macro of that name: the member
namespace no_raw {
  int val;                                      // hides ::val here
  static_assert(s.val!() == 1);                 // the member, whatever unqualified lookup finds
}

// `name!(...)` without a receiver finds members only where ordinary lookup
// does.
constexpr int e5 = only_member!();

// obj.name!(...) with no member `name`: the free declarations, called with
// the object first.
consteval auto free_val_impl(seq receiver, seq args) -> seq {
  return ^^{ ((\(receiver)).v + (\(args))) };
}
[[=std::meta::macro_expr(^^free_val_impl)]] decltype(auto) plus(const S&, int) = default;
static_assert(s.plus!(41) == 42);
constexpr const S* ps = &s;
consteval auto free_ptr_impl(seq receiver, seq args) -> seq {
  return ^^{ ((\(receiver))->v + (\(args))) };
}
[[=std::meta::macro_expr(^^free_ptr_impl)]] decltype(auto) pplus(const S&, int) = default;
static_assert(ps->pplus!(41) == 42);            // selected with `*ps` as first argument; receiver is `ps`
constexpr int e6 = s.plus!("x");

// expected-error@-65 {{expected primary-expression before 'int'}}
// expected-error-re@-66 {{expected '{{.}}' to end the arguments of expression macro 'expr_id'}}
// expected-error@-59 {{expected primary-expression before 'int'}}
// expected-error-re@-60 {{expected '{{.}}' to end the arguments of expression macro 'both'}}
// expected-error-re@-60 {{no matching function for call to 'both{{.}}const char {{.}}5{{..}}'}}
// expected-error-re@-61 {{invalid conversion from 'const char{{.}}' to 'int' {{.}}-fpermissive{{.}}}}
// expected-error-re@-61 {{'both!' selects 'consteval seq both{{.}}seq, seq{{.}}', which is not an expres}}
// expected-error@-24 {{macro 'only_member' has not been declared}}
// expected-error-re@-10 {{no matching function for call to 'plus{{.}}const S{{.}}, const char {{.}}2{{..}}'}}
// expected-error-re@-11 {{invalid conversion from 'const char{{.}}' to 'int' {{.}}-fpermissive{{.}}}}
