// Converted from gcc/testsuite/g++.dg/decorators/neg-metafn.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// X2 decorators — the expression after @ is a postfix-expression (parenthesize anything else) that is called with one std::meta::info, the real entity while it is open, and gives a std::meta::decorator_result; tokens it adds must parse where they go

#include <meta>
#include <string_view>

using seq = std::meta::token_sequence;
using result = std::meta::decorator_result;

consteval result good(std::meta::info) { return std::meta::keep(); }
consteval std::meta::info returns_info(std::meta::info p) { return p; }
consteval int returns_int(std::meta::info) { return 0; }
consteval std::string_view returns_text(std::meta::info) { return "int v;"; }
consteval seq returns_tokens(std::meta::info) { return ^^{ int v; }; }
consteval auto takes_int(int) -> result { return std::meta::keep(); }
consteval auto takes_tokens(seq) -> result { return std::meta::keep(); }
consteval auto two_params(std::meta::info, std::meta::info) -> result { return std::meta::keep(); }
consteval auto with_default(std::meta::info, int = 0) -> result { return std::meta::keep(); }
template <int N> consteval auto templ(std::meta::info) -> result {
  return std::meta::add_members(^^{ int t[\(std::meta::reflect_constant(N))]; });
}
int variable;
struct Type {};
constexpr auto lambda = [](std::meta::info) consteval -> result {
  return std::meta::add_members(^^{ int from_lambda; });
};

@undeclared struct A {};        // expected-error {{not declared}}
@variable struct B {};          // expected-error {{cannot be used as a function}}
@Type struct C {};              // expected-error {{}}
@returns_info struct D0 {};     // expected-error {{a decorator must return 'std::meta::decorator_result', not 'std::meta::info'}}
@returns_int struct D1 {};      // expected-error {{a decorator must return 'std::meta::decorator_result', not 'int'}}
@returns_text struct D2 {};     // expected-error {{a decorator must return 'std::meta::decorator_result', not 'std::string_view'}}
@returns_tokens struct D3 {};   // expected-error-re {{a decorator must return 'std::meta::decorator_result', not {{.}}seq{{.}}}}  no redefine shorthand
@takes_int struct E0 {};        // expected-error {{cannot convert}}
@takes_tokens struct E1 {};     // expected-error {{could not convert}}
@two_params struct F {};        // expected-error {{too few arguments}}
@good(1) struct G {};           // expected-error {{cannot convert}}
@good @variable struct H {};    // expected-error {{cannot be used as a function}}

// Any expression that can be called with one info: a function, an
// overload set, a template-id, a callable object, a call that returns a
// callable; parenthesized: an address, a conditional.
@templ<2> struct I {};
static_assert(sizeof(I) == 2 * sizeof(int));
@(&good) struct J {};
@(good) struct K {};
@lambda struct M {};
static_assert(sizeof(M::from_lambda) == sizeof(int));
@with_default struct O {};
consteval auto over(std::meta::info) -> result {
  return std::meta::add_members(^^{ int from_info; });
}
consteval auto over(int) -> result { return std::meta::keep(); }
@over struct P {};
static_assert(sizeof(P::from_info) == sizeof(int));
@(true ? good : good) struct Q {};

// --- Tokens of add_members are parsed at once as members of the open
// class, those of define_outside after the declaration in the enclosing
// namespace.  The error is in the literal, with a note "in token sequence
// injected here" at the decorators.
consteval auto statement(std::meta::info) -> result { return std::meta::add_members(^^{ return 0; }); }   // expected-error {{expected unqualified-id}}
consteval auto incomplete(std::meta::info) -> result { return std::meta::add_members(^^{ int v }); }      // expected-error {{expected}}
consteval auto bad_type(std::meta::info) -> result { return std::meta::add_members(^^{ undeclared_type v; }); } // expected-error {{does not name a type}}
@statement struct Q1 {};        // expected-note {{in token sequence injected here}}
@incomplete struct Q4 {};       // expected-note {{in token sequence injected here}}
@bad_type struct Q5 {};         // expected-note {{in token sequence injected here}}

// A namespace is a fine define_outside at namespace scope.
consteval auto ns_decl(std::meta::info) -> result {
  return std::meta::define_outside(^^{ namespace made_by_decorator { int x = 1; } });
}
@ns_decl struct Q3 {};
int use_ns = made_by_decorator::x;

// The written declaration is the real one: its errors are its own.
@good struct R { undeclared_type v; };          // expected-error {{does not name a type}}
