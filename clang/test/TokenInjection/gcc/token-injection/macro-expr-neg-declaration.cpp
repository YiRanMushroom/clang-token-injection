// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-neg-declaration.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3, project form (macro_expr) — errors at an annotated declaration: return type other than decltype(auto), a body, an impl without the macro signature, the annotation on a non-function
// PROJECT DESIGN (milestones-r1.md M8): "the return type must be written
// `decltype(auto)`; no function body is needed"; "impl has the same
// signature as an M4 macro".  The type of an invocation is the type of the
// expansion, so a declared return type would be a promise nobody checks.
// (The paper's macros may declare one: `__macro id(int x) -> int`.)

#include <concepts>
#include <meta>

using seq = std::meta::token_sequence;

consteval auto impl(seq, seq args) -> seq { return args; }

// Accepted: leading and trailing form.
[[=std::meta::macro_expr(^^impl)]] decltype(auto) ok1(int) = default;
[[=std::meta::macro_expr(^^impl)]] auto ok2(int) -> decltype(auto) = default;
static_assert(ok1!(1) + ok2!(2) == 3);

// Rejected return types; the error is at the declaration, used or not.
[[=std::meta::macro_expr(^^impl)]] void r_void(int) = default;
[[=std::meta::macro_expr(^^impl)]] int r_int(int) = default;
[[=std::meta::macro_expr(^^impl)]] auto r_auto(int) = default;
[[=std::meta::macro_expr(^^impl)]] auto r_trailing_int(int) -> int = default;
[[=std::meta::macro_expr(^^impl)]] auto&& r_auto_ref(int) = default;
[[=std::meta::macro_expr(^^impl)]] decltype(0) r_decltype_expr(int) = default;
template <class T>
[[=std::meta::macro_expr(^^impl)]] T&& r_fwd(T&&) = default;
template <class T>
[[=std::meta::macro_expr(^^impl)]] auto r_tdecl(T t) -> decltype(t) = default;
struct S {
  [[=std::meta::macro_expr(^^impl)]] friend decltype(auto) ok(S&, int) = default;
  [[=std::meta::macro_expr(^^impl)]] int r_mem(int) = default;
  [[=std::meta::macro_expr(^^impl)]] static void r_static() = default;
};
// DECISION NEEDED: a constrained placeholder, `std::integral decltype(auto) f(int);`
// Assumed: rejected too; the rule is spelled "must be written decltype(auto)".
[[=std::meta::macro_expr(^^impl)]] std::integral decltype(auto) r_constrained(int) = default;

// DECISION NEEDED: an annotated declaration that also has a body.
// "No function body is needed."  Assumed: a body is an error; it would
// deduce a return type that plays no role.
[[=std::meta::macro_expr(^^impl)]]
decltype(auto) defined(int x) { return x; }

// The annotation's argument must reflect a consteval function with the macro
// signature (token_sequence receiver, token_sequence args) -> token_sequence.
// The impl is checked when a call selects the declaration, not at the
// declaration: it is called like a raw-token macro and the errors are those
// of that call.  (The declarations n1, n2, n5..n8 below are accepted.)
int not_a_function;
struct T {};
consteval auto one_param(seq args) -> seq { return args; }
consteval auto per_argument(std::meta::token, std::meta::token) -> seq { return ^^{ 0 }; }
consteval auto with_info(std::meta::info, seq) -> seq { return ^^{ 0 }; }
consteval auto returns_int(seq, seq) -> int { return 0; }
[[=std::meta::macro_expr(^^not_a_function)]] decltype(auto) n1(int) = default;
[[=std::meta::macro_expr(^^T)]]              decltype(auto) n2(int) = default;
[[=std::meta::macro_expr(42)]]               decltype(auto) n3(int) = default;
[[=std::meta::macro_expr()]]                 decltype(auto) n4(int) = default;
[[=std::meta::macro_expr(^^one_param)]]      decltype(auto) n5(int) = default;
[[=std::meta::macro_expr(^^per_argument)]]   decltype(auto) n6(int, int) = default;
[[=std::meta::macro_expr(^^with_info)]]      decltype(auto) n7(int) = default;
[[=std::meta::macro_expr(^^returns_int)]]    decltype(auto) n8(int) = default;

// Two annotations; the annotation on something that is not a function.
[[=std::meta::macro_expr(^^impl), =std::meta::macro_expr(^^impl)]]
decltype(auto) twice(int) = default;
[[=std::meta::macro_expr(^^impl)]] int variable;
struct [[=std::meta::macro_expr(^^impl)]] Class {};

// An impl may itself be usable as a raw-token macro: it is an ordinary
// function with the macro signature.
static_assert(impl!(7) == 7);

// TODO(diag): "a macro_expr declaration must have return type decltype(auto)".

constexpr int u1 = n1!(0);
constexpr int u5 = n5!(0);
constexpr int u6 = n6!(0, 0);
constexpr int u7 = n7!(0);
constexpr int u8 = n8!(0);

// expected-error-re@-63 {{expression macro 'void r_void{{.}}int{{.}}' must be declared with return type}}
// expected-error-re@-63 {{expression macro 'int r_int{{.}}int{{.}}' must be declared with return type 'd}}
// expected-error-re@-63 {{expression macro 'auto r_auto{{.}}int{{.}}' must be declared with return type}}
// expected-error-re@-63 {{expression macro 'int r_trailing_int{{.}}int{{.}}' must be declared with retur}}
// expected-error-re@-63 {{expression macro 'auto{{..}} r_auto_ref{{.}}int{{.}}' must be declared with return}}
// expected-error-re@-63 {{expression macro 'int r_decltype_expr{{.}}int{{.}}' must be declared with retu}}
// expected-error-re@-57 {{expression macro 'int S::r_mem{{.}}int{{.}}' is declared as a member; macros a}}
// expected-error-re@-58 {{expression macro 'int S::r_mem{{.}}int{{.}}' must be declared with return type}}
// expected-error-re@-58 {{expression macro 'static void S::r_static{{..}}' is declared as a member;}}
// expected-error-re@-59 {{expression macro 'static void S::r_static{{..}}' must be declared with ret}}
// expected-error-re@-56 {{expression macro 'decltype{{.}}auto{{.}} {{.}}requires std::integral<<placeholder>}}
// expected-error-re@-51 {{expression macro 'decltype{{.}}auto{{.}} defined{{.}}int{{.}}' cannot have a body}}
// expected-error-re@-37 {{no matching function for call to 'std::meta::macro_expr::macro_expr{{.}}in}}
// expected-error-re@-38 {{'decltype{{.}}auto{{.}} n3{{.}}int{{.}}' cannot be defaulted}}
// expected-error-re@-38 {{no matching function for call to 'std::meta::macro_expr::macro_expr{{..}}'}}
// expected-error-re@-39 {{'decltype{{.}}auto{{.}} n4{{.}}int{{.}}' cannot be defaulted}}
// expected-error@-22 {{'not_a_function' cannot be used as a function}}
// expected-error-re@-22 {{too many arguments to function 'consteval seq one_param{{.}}seq{{.}}'}}
// expected-error-re@-22 {{could not convert 'std::meta::__tokens_literal{{....}}  {{..}}' from 'std::met}}
// expected-error@-22 {{cannot convert 'std::meta::token_sequence' to 'std::meta::info'}}
// expected-error-re@-22 {{could not convert 'returns_int{{.}}std::meta::__tokens_literal{{....}}  {{..}}, st}}
