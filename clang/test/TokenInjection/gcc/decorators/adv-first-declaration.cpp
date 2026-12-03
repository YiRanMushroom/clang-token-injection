// Converted from gcc/testsuite/g++.dg/decorators/adv-first-declaration.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Adversarial round 1, rules 6a and 6b (bug 5; reproducers 06, 06b, 19):
// discard and replace only at the first declaration; set_body and
// set_initializer give the declaration they are written on its body or
// initializer: on a declaration without a definition they supply one, and
// a later hand-written definition is a redefinition (`@si extern int v2;
// int v2 = 2;' gave 42 silently).
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>
using namespace std::meta;

consteval decorator_result sb(info f) { set_body(f, ^^{ { return 42; } }); return keep(); }
consteval decorator_result si(info v) { set_initializer(v, ^^{ = 42 }); return keep(); }
consteval decorator_result dis(info) { return discard(); }

@si extern int v2;		// expected-note {{previously defined here}}
int v2 = 2;			// expected-error {{redefinition of 'int v2'}}

@sb int f3();			// expected-note {{previously defined here}}
int f3() { return 3; }		// expected-error {{redefinition of 'int f3()'}}

struct S { @sb int g(); };
int S::g() { return 0; }	// expected-error {{redefinition}}

int h(int);
int r3 = h(5);
@dis int h(int x) { return x; }	// expected-error-re {{'discard': only the decorators of the first declaration of 'int h{{.}}int{{.}}' can change it}}

struct Fwd;
@dis struct Fwd { };		// expected-error {{'discard': only the decorators of the first declaration}}

// Fine: the first declaration, a definition, or a definition after a
// declaration (set_body, set_initializer and default arguments of a later
// declaration).
@sb int ok1() { return 1; }
@si int ok2 = 1;
@dis int ok4() { return 3; }
@dis int ok5();
int f1();
@sb int f1() { return 1; }
extern int v1;
@si int v1 = 1;
// dg2lit: was { dg-prune-output "body given by 'set_body' here" }
