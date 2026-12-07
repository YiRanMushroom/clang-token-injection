// Converted from gcc/testsuite/g++.dg/decorators/set-body-errors.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::set_body and set_initializer: errors.  From a consteval block
// any target is now refused first ("can change only the declaration being
// decorated"); the other diagnostics are checked from the target's own
// decorators where they can still occur.

// clang: the errors of the evaluation are notes of the error of the
// constant expression or of the call of the decorator (as in
// annotate-neg.cpp); Clang words "expected primary-expression" as "expected
// expression" and "unexpected token in injected token sequence" as
// "unexpected token in injected tokens".
#include <meta>

using info = std::meta::info;
using namespace std::meta;

int done() { return 1; }		// expected-note {{declared here}}
consteval { set_body(^^done, ^^{ { return 2; } }); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{'set_body' can change only the declaration being decorated}}

int var = 1;				// expected-note {{declared here}}
consteval { set_initializer(^^var, ^^{ = 2 }); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{'set_initializer' can change only the declaration being decorated}}

// The kind of the target is checked first.
consteval { set_body(^^int, ^^{ { } }); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{'set_body' applies to a function}}
consteval { set_initializer(^^done, ^^{ = 1 }); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{'set_initializer' applies to a variable, a non-static data member or a function parameter}}

consteval decorator_result bad_tokens(info f) {
  set_body(f, ^^{ { return 1 +; } });
  // Errors in the given code are reported at the declaration it goes to.
  return keep();
}
@bad_tokens int g() { return 0; }	// expected-error {{expected expression}} expected-note {{body set here}}

consteval decorator_result not_a_body(info f) {
  set_body(f, ^^{ return 1; });
  return keep();
}
@not_a_body int h() { return 0; }	// expected-error {{the call of the decorator is not a constant expression}} expected-note@*:* {{must begin with '{', 'try'}}

consteval decorator_result bad_init(info v) {
  set_initializer(v, ^^{ = ; });
  // Errors in the given code are reported at the declaration it goes to.
  return keep();
}
@bad_init int bi = 1;	// expected-error {{expected expression}} expected-error {{unexpected token in injected tokens}} expected-note {{initializer set here}}

consteval decorator_result paren_init(info v) {
  set_initializer(v, ^^{ (1) });
  return keep();
}

struct S {
  S() = default;			// expected-note {{declared here}}
  void del() = delete;			// expected-note {{declared here}}
  @paren_init int m = 0;		// expected-error {{the call of the decorator is not a constant expression}} expected-note@*:* {{must begin with '=' or '{'}}
  consteval { set_body(^^S::S, ^^{ { } }); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{'set_body' can change only the declaration being decorated}}
  consteval { set_body(^^del, ^^{ { } }); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{'set_body' can change only the declaration being decorated}}
};

void declared();			// expected-note {{declared here}}
consteval { set_body(^^declared, ^^{ { } }); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{'set_body' can change only the declaration being decorated}}

void with_param(int p = 1);		// expected-note {{declared here}}
consteval { set_initializer(parameters_of(^^with_param)[0], ^^{ = 2 }); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{'set_initializer' can change only the declaration being decorated}}

static_assert((set_body(^^done, ^^{ { } }), true));	// expected-error {{static assertion expression is not an integral constant expression}} expected-note@*:* {{'set_body' not evaluated from 'consteval' block}}

struct Closed { int x = 1; };		// expected-note {{declared here}}
consteval { set_initializer(^^Closed::x, ^^{ = 2 }); }	// expected-error {{could not evaluate consteval block}} expected-note@*:* {{'set_initializer' can change only the declaration being decorated}}

// dg2lit: was { dg-prune-output "in 'constexpr' expansion" }
