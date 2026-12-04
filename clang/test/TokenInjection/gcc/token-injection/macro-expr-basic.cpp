// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-basic.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3, project form (expression macros) — an expression macro declaration: f!(args) and obj.f!(args) select the declaration like a call, then impl(receiver, args) is evaluated on the tokens and its result is parsed as one expression
// Round 3: the expression macros are declared as consteval name!(params) = impl;
// (a receiver macro with this before its first parameter); the annotation
// form was removed on 2026-12-04 (macro-expr-annotation-neg.C).
// PROJECT DESIGN (milestones-r1.md M8).  What the impl receives is the same
// as for a raw-token macro (M4/M7): `receiver` is the tokens left of the dot
// or arrow (empty if there is none), `args` is everything between the
// brackets, unsplit.  The parsed argument expressions serve only to select a
// declaration: nothing is converted, nothing is evaluated once.
// Two differences from a raw-token macro: the declaration is selected by
// type, and the expansion must be exactly one expression, which is the unit
// that replaces the invocation.

#include <algorithm>
#include <concepts>
#include <meta>
#include <utility>
#include <vector>

using seq = std::meta::token_sequence;

// --- Free function. ---
consteval auto id_impl(seq, seq args) -> seq { return args; }
consteval id!(int x) = id_impl;               // declaration only, never defined

// The expansion is ONE expression: tokens around the invocation do not reach
// into it (a raw-token macro gives 7: m4/precedence-pitfall.C).
static_assert(id!(1 + 2) * 3 == 9);
static_assert(2 * id!(3 + 4) == 14);
// ... and an argument pasted whole is that one parsed operand (parse cache):
// it means what it meant at the call, also next to an operator.
consteval auto twice_impl(seq, seq args) -> seq { return ^^{ \(args) * 2 }; }
consteval auto twice_ok_impl(seq, seq args) -> seq { return ^^{ (\(args)) * 2 }; }
consteval twice_bad!(int) = twice_impl;
consteval twice!(int) = twice_ok_impl;
static_assert(twice_bad!(1 + 2) == 6);          // (1 + 2) * 2, not 1 + 2 * 2
static_assert(twice!(1 + 2) == 6);

// The type of the invocation is the type of the expansion.  No conversion to
// the parameter type (the paper converts: its id!(2L) is int).
static_assert(std::same_as<decltype(id!(1)), int>);
static_assert(std::same_as<decltype(id!(2L)), long>);
int g;
static_assert(std::same_as<decltype((id!(g))), int&>);  // value category too

// What the impl receives.
consteval auto count_impl(seq receiver, seq args) -> seq {
  return ^^{ \(std::meta::reflect_constant(receiver.size() * 100 + args.size())) };
}
consteval count!(int, int) = count_impl;
consteval count!() = count_impl;
static_assert(count!(1, 2) == 3);               // 1 , 2 — unsplit, comma included
static_assert(count!(1 + 1, (2)) == 7);
static_assert(count!() == 0);

// Several arguments: the impl splits, like any macro (M5 split_commas).
consteval auto sub_impl(seq, seq args) -> seq {
  auto p = std::meta::split_commas(args);
  return ^^{ (\(p[0])) - (\(p[1])) };
}
consteval sub!(int, int) = sub_impl;
static_assert(sub!(5, 3) == 2);
static_assert(sub!(sub!(9, 1), sub!(4, 1)) == 5);
// A comma inside `< >` in an argument: the compiler parsed
// `std::pair<int, int>(1, 2).first` as one argument expression, but the impl
// gets tokens, and split_commas does not understand `< >` unless asked.
// Nothing special is done: the impl sees three pieces here and this is an
// error in the expanded code.
constexpr int lt = sub!(std::pair<int, int>(3, 2).first, 1);
static_assert(sub!((std::pair<int, int>(3, 2).first), 1) == 2);
consteval auto sub_angle_impl(seq, seq args) -> seq {
  auto p = std::meta::split_commas(args, {.angle_brackets = true});
  return ^^{ (\(p[0])) - (\(p[1])) };
}
consteval sub_angle!(int, int) = sub_angle_impl;
static_assert(sub_angle!(std::pair<int, int>(3, 2).first, 1) == 2);

// --- Member function: the receiver is the tokens left of the dot/arrow. ---
consteval auto scaled_impl(seq receiver, seq args) -> seq {
  return ^^{ (\(receiver)).v * (\(args)) };
}
consteval auto arrow_scaled_impl(seq receiver, seq args) -> seq {
  return ^^{ (\(receiver))->v * (\(args)) };
}
consteval auto make_impl(seq, seq args) -> seq { return ^^{ ::Num{\(args)} }; }
struct Num {
  int v;
  consteval scaled!(this const Num&, int k) = scaled_impl;
  consteval pscaled!(this const Num&, int k) = arrow_scaled_impl;
  // (macros are not members: make_num is declared after the class)
  consteval count!(this const Num&, int) = count_impl;
}; consteval make_num!(int v) = make_impl;
constexpr Num n{7};
static_assert(n.scaled!(2) == 14);
static_assert(n.scaled!(1 + 1) == 14);
static_assert((&n)->pscaled!(2) == 14);         // receiver is `(&n)`: the impl wrote `->`
static_assert(make_num!(3).v == 3);
static_assert(n.count!(5) == 101);
static_assert(Num{1}.count!(5) == 401);         // Num { 1 }
// `ptr->f!()` for an expression macro: the member is selected through the
// pointer, the receiver is the tokens left of the arrow, as in M7; an impl
// that serves both asks std::meta::macro_receiver_is_arrow().
constexpr int arrow_dot = (&n)->scaled!(2);     // expands to ((&n)).v * (2)

// The declaration needs no definition and is never odr-used; a redeclaration
// is fine.
decltype(auto) id(int x);
static_assert(id!(4) == 4);

consteval auto any_scaled_impl(seq receiver, seq args) -> seq {
  if (std::meta::macro_receiver_is_arrow())
    return ^^{ (\(receiver))->v * (\(args)) };
  return ^^{ (\(receiver)).v * (\(args)) };
}
struct Num2 {
  int v;
  consteval scaled!(this const Num2&, int k) = any_scaled_impl;
};
constexpr Num2 n2{7};
static_assert(n2.scaled!(2) == 14 && (&n2)->scaled!(3) == 21);

// All three brackets.
static_assert(id![4] == 4 && id!{5} == 5 && n2.scaled![2] == 14);

// clang: Clang words the parse errors of the expansion of line 72 and the
// member access through a pointer of line 106 differently (GCC: "wrong number
// of template arguments", "expected primary-expression before 'int'",
// "expected ')' before 'int'"; "request for member 'v' in '& n', which is of
// pointer type 'const Num*'"); other notes are ignored.
// expected-note@72 {{in expansion of macro 'sub'}}
// expected-error@72 {{expected '>'}}
// expected-error@72 {{type name requires a specifier or qualifier}}
// expected-error@72 {{expected ')'}}
// expected-error@72 {{expected expression}}
// expected-note@106 {{in expansion of macro 'scaled'}}
// expected-error@106 {{member reference type 'const Num *' is a pointer; did you mean to use '->'?}}
