// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-neg-use.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3, project form (macro_expr) — errors at a use: an annotated function called without `!`, `!` selecting an unannotated function, an expansion that is not one expression, an impl that throws
// PROJECT DESIGN (milestones-r1.md M8): "input and output can only be
// expressions"; the `!` and the annotation on the selected declaration must
// agree.
// DECISION NEEDED: calling an annotated declaration without `!`, and `!` on an unannotated function selected by overload resolution.
// The milestone text does not state these.  Assumed: both are errors, decided
// on the declaration overload resolution selected.

#include <meta>

using seq = std::meta::token_sequence;

consteval auto id_impl(seq, seq args) -> seq { return args; }
[[=std::meta::macro_expr(^^id_impl)]] decltype(auto) macro_fn(int) = default;
constexpr int plain_fn(int x) { return x; }
static_assert(macro_fn!(1) == 1);

// --- `!` and annotation must agree. ---
constexpr int a = macro_fn(1);                  // annotated, no `!`
constexpr int b = plain_fn!(1);                 // no annotated declaration found: a raw-token invocation of a non-macro
[[=std::meta::macro_expr(^^id_impl)]] decltype(auto) mixed(int) = default;
constexpr int mixed(double) { return -1; }
static_assert(mixed!(1) == 1 and mixed(1.0) == -1);
constexpr int c = mixed!(1.0);                  // selects mixed(double)
constexpr int d = mixed(1);                     // selects mixed(int)
auto pf = &macro_fn;                            // no definition, undeduced return type
static_assert(sizeof(macro_fn!(1)) == sizeof(int));
constexpr auto sz = sizeof(macro_fn(1));

consteval auto self_impl(seq receiver, seq) -> seq { return receiver; }
struct S {
  int v;
  [[=std::meta::macro_expr(^^self_impl)]] friend decltype(auto) self(const S&) = default;
  constexpr int value() const { return v; }
};
constexpr S s{3};
static_assert(s.self!().v == 3);
constexpr int e = s.value!();
constexpr S f = self(s);

// --- Spliced (2026-12-02): the expansion need not be one expression; it
// parses or fails in place, together with the tokens after the call. ---
consteval auto stmt_impl(seq, seq a) -> seq { return ^^{ if (\(a)) { } }; }
consteval auto decl_impl(seq, seq a) -> seq { return ^^{ int v = \(a); }; }
consteval auto semi_impl(seq, seq a) -> seq { return ^^{ \(a); }; }
consteval auto two_impl(seq, seq a) -> seq { return ^^{ \(a) 1 }; }
consteval auto empty_impl(seq, seq) -> seq { return ^^{ }; }
consteval auto open_impl(seq, seq a) -> seq { return ^^{ (\(a) }; }
consteval auto tail_impl(seq, seq a) -> seq { return ^^{ \(a) + }; }
consteval auto type_impl(seq, seq) -> seq { return ^^{ int }; }
[[=std::meta::macro_expr(^^stmt_impl)]]  decltype(auto) m_stmt(bool) = default;
[[=std::meta::macro_expr(^^decl_impl)]]  decltype(auto) m_decl(int) = default;
[[=std::meta::macro_expr(^^semi_impl)]]  decltype(auto) m_semi(int) = default;
[[=std::meta::macro_expr(^^two_impl)]]   decltype(auto) m_two(int) = default;
[[=std::meta::macro_expr(^^empty_impl)]] decltype(auto) m_empty(int) = default;
[[=std::meta::macro_expr(^^open_impl)]]  decltype(auto) m_open(int) = default;
[[=std::meta::macro_expr(^^tail_impl)]]  decltype(auto) m_tail(int) = default;
[[=std::meta::macro_expr(^^type_impl)]]  decltype(auto) m_type(int) = default;
void g() {
  m_stmt!(true);
  m_decl!(1);
  m_semi!(1);
  int h = m_two!(1);
  int i = m_empty!(1);
  int j = m_open!(1);
  int k = m_tail!(1) 2;
  m_type!(1) l = 0;
}
// Not in a position that wants a declaration.
macro_fn!(1);

// --- Arguments. ---
// With an annotated declaration found, arguments that are not expressions
// leave only the raw-token path, and `macro_fn` is not a raw-token macro.
int v1 = macro_fn!(int);
int v2 = macro_fn!(1 +);
int v3 = macro_fn!();                           // parses; no macro_fn() is viable
int v4 = macro_fn!(1, 2);
// DECISION NEEDED: a braced-init-list argument, `f!({1, 2, 3})`.
// A call `f({1, 2, 3})` is valid although `{1, 2, 3}` is not an expression.
// Assumed: accepted for selection, as in a call; the impl gets the tokens.
struct Agg { int a, b; };
consteval auto agg_impl(seq, seq args) -> seq { return ^^{ ::Agg \(args) .b }; }
[[=std::meta::macro_expr(^^agg_impl)]] decltype(auto) second_of(Agg) = default;
static_assert(second_of!({1, 2}) == 2);

// --- The impl fails. ---
consteval auto throwing_impl(seq, seq) -> seq { throw "not supported"; }
[[=std::meta::macro_expr(^^throwing_impl)]] decltype(auto) thrower(int) = default;
int t = thrower!(1);

// TODO(diag): "macro_fn is declared macro_expr; write macro_fn!(...)"; for
// expansion errors, point into the impl's literal and add a note at the use.

// expected-error-re@-76 {{'decltype{{.}}auto{{.}} macro_fn{{.}}int{{.}}' is an expression macro: write 'macro_fn}}
// expected-error@-76 {{cannot convert 'std::meta::token_sequence' to 'int'}}
// expected-error-re@-73 {{'mixed!' selects 'constexpr int mixed{{.}}double{{.}}', which is not an expres}}
// expected-error-re@-73 {{'decltype{{.}}auto{{.}} mixed{{.}}int{{.}}' is an expression macro: write 'mixed!{{.....}}}}
// expected-error-re@-73 {{'decltype{{.}}auto{{.}} macro_fn{{.}}int{{.}}' is an expression macro: write 'macro_fn}}
// expected-error-re@-72 {{'decltype{{.}}auto{{.}} macro_fn{{.}}int{{.}}' is an expression macro: write 'macro_fn}}
// expected-error@-63 {{macro 'value' has not been declared}}
// expected-error-re@-63 {{'decltype{{.}}auto{{.}} self{{.}}const S{{..}}' is an expression macro: write 'self!{{..}}}}
// expected-note@-40 {{in expansion of macro 'm_two'}}
// expected-error@-58 {{expected ',' or ';' before numeric constant}}
// expected-error@-41 {{expected primary-expression before ';' token}}
// expected-note@-41 {{in expansion of macro 'm_open'}}
// expected-error-re@-42 {{expected '{{.}}' before ';' token}}
// expected-error@-38 {{expected unqualified-id before numeric constant}}
// expected-error@-34 {{expected primary-expression before 'int'}}
// expected-error-re@-35 {{expected '{{.}}' to end the arguments of expression macro 'macro_fn'}}
// expected-error-re@-35 {{expected primary-expression before '{{.}}' token}}
// expected-error-re@-35 {{no matching function for call to 'macro_fn{{..}}'}}
// expected-error-re@-35 {{no matching function for call to 'macro_fn{{.}}int, int{{.}}'}}
// expected-error-re@-24 {{uncaught exception '{{.}}const char{{...}}not supported{{.}}'}}
