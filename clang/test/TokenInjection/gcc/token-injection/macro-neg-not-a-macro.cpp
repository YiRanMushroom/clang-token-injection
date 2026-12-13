// Converted from gcc/testsuite/g++.dg/token-injection/macro-neg-not-a-macro.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3, project form (raw-token macro) — what `name!(...)` rejects: names that are not functions with the macro signature (token_sequence receiver, token_sequence args) -> token_sequence
// PROJECT DESIGN (milestones-r1.md, M4).  There is no macro declaration,
// so "not a macro" means: the call `name(^^{ }, ^^{...})` is not a valid constant
// expression of type std::meta::token_sequence.
// DECISION NEEDED: how exact the fixed signature has to be.
// milestones-r1.md says the signature is fixed.  Assumed: the function must
// be callable with two token_sequence arguments and return something
// convertible to token_sequence (so returning a list_builder works, and
// `auto` return types are fine); lambdas, variables and function templates
// are not macros.
// TODO(diag): ideally the error says that `name!(...)` needs a consteval
// function over token sequences, not just "no matching function".

#include <meta>
#include <gtl/tokens>

using seq = std::meta::token_sequence;

int variable = 0;
int plain(int);
struct Type {};
template <class T> struct Tmpl {};
namespace ns {}
enum E { enumerator };

consteval auto identity(seq, seq arg) -> seq { return arg; }

constexpr int a = variable!(1);
constexpr int b = plain!(1);
constexpr int c = Type!(1);
constexpr int d = Tmpl!(1);
constexpr int e = ns!(1);
constexpr int f = enumerator!(1);
constexpr int g = undeclared!(1);
constexpr int h = int!(1);
constexpr int i = 5!(1);

// Without `!` the function is an ordinary function: its arguments are
// expressions, not tokens.
constexpr int j = identity(1);
constexpr int k = identity(^^{ }, ^^{ 1 });
static_assert(identity(^^{ }, ^^{ 1 }) == ^^{ 1 });
static_assert(identity!(1) == 1);

// `name!` without a bracket after it is `name!()` (2026-12-02): here the
// expansion is empty, so `l` is 1 and `m` has no initializer expression.
constexpr int l = identity! 1;
constexpr int m = identity!;

// Wrong shapes of the function.
consteval auto one_param(seq x) -> seq { return x; }
consteval auto three_params(seq, seq, seq) -> seq { return ^^{ 0 }; }
consteval auto returns_int(seq, seq) -> int { return 0; }
consteval auto takes_ints(int, int) -> seq { return ^^{ 0 }; }
constexpr auto not_consteval(seq, seq x) -> seq { return x; }
constexpr auto lambda = [](seq, seq x) consteval -> seq { return x; };
constexpr int m1 = one_param!(1);
constexpr int m2 = three_params!(1, 2, 3);
constexpr int m3 = returns_int!(1);
constexpr int m4 = takes_ints!(1, 2);
constexpr int m5 = lambda!(1);

// Accepted variations (see the DECISION NEEDED above).
consteval auto deduced(seq, seq x) { return x; }
consteval auto builder(seq, seq x) { auto b = gtl::list_builder(^^{ + }); b += x; b += x; return b; }
static_assert(deduced!(4) == 4);
static_assert(builder!(4) == 8);

// Expected diagnostics, as the compiler reports them (line numbers are absolute).

// expected-error@-43 {{'variable' is not a macro}}
// expected-error@-43 {{cannot convert 'std::meta::token_sequence' to 'int'}}
// expected-error@-43 {{'Type' is not a macro}}
// expected-error@-43 {{'Tmpl' is not a macro}}
// expected-error@-43 {{'ns' is not a macro}}
// expected-error@-43 {{'enumerator' is not a macro}}
// expected-error@-43 {{macro 'undeclared' has not been declared}}
// expected-error@-43 {{expected primary-expression before 'int'}}
// expected-error@-43 {{expected ',' or ';' before '!' token}}
// expected-error-re@-40 {{could not convert '1' from 'int' to 'seq' {{.}}aka 'std::meta::token_seque}}
// expected-error-re@-40 {{cannot convert 'seq' {{.}}aka 'std::meta::token_sequence'{{.}} to 'const int'}}
// expected-error@-34 {{expected primary-expression before ';' token}}
// expected-error-re@-26 {{too many arguments to function 'consteval seq one_param{{.}}seq{{.}}'}}
// expected-error-re@-26 {{too few arguments to function 'consteval seq three_params{{.}}seq, seq, se}}
// expected-error-re@-26 {{could not convert 'returns_int{{.}}std::meta::__tokens_literal{{....}}  {{..}}, st}}
// expected-error@-26 {{cannot convert 'std::meta::token_sequence' to 'int'}}
// expected-error@-26 {{'lambda' is not a macro}}
