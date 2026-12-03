// Converted from gcc/testsuite/g++.dg/decorators/adv-replace-kinds.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Adversarial round 1, rule 4 (reproducers 02, 04, 04b): the kind a
// replacement must keep is one entry of a fixed list (class, union,
// enumeration, function, variable, alias, concept, namespace; a template of
// one of them is a kind of its own); a member stays static or non-static.
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>
using namespace std::meta;

#define REP(name, ...) consteval decorator_result name(info) { return replace(^^{ __VA_ARGS__ }); }

REP(r_union, union U0 { int a; float b; };)
@r_union struct U0 { int a; };		// expected-error {{same kind}}
// expected-note@-1 {{'U0' is a class; the replacement declares a union}}

REP(r_fntmpl, template <class T> T f3(T t) { return t; })
@r_fntmpl int f3(int x) { return x; }	// expected-error {{same kind}}
// expected-note@-1 {{'f3' is a function; the replacement declares a function template}}

REP(r_var_tmpl, template <class T> T v4 = T(4);)
@r_var_tmpl int v4 = 4;			// expected-error {{same kind}}

REP(r_tmpl_class, template <class T> struct C8 { T t; };)
@r_tmpl_class struct C8 { int t; };	// expected-error {{same kind}}

REP(r_static_fn, static int g5() { return 5; })
struct S5 { @r_static_fn int g5() { return 5; } };	// expected-error {{same kind}}
// expected-note@-1 {{'g5' is a non-static member function; the replacement declares a function}}

REP(r_static_dm, static constexpr int d6 = 6;)
struct S6 { @r_static_dm int d6; };	// expected-error {{same kind}}

REP(r_nonstatic_fn, int g7() { return 7; })
struct S7 { @r_nonstatic_fn static int g7() { return 7; } };	// expected-error {{same kind}}

REP(r_enum, enum C9 { e9 };)
@r_enum struct C9 { };			// expected-error {{same kind}}

REP(r_alias, using C10 = int;)
@r_alias struct C10 { };		// expected-error {{same kind}}

REP(r_fnptr, int (*f11)(int) = nullptr;)
@r_fnptr int f11(int x) { return x; }	// expected-error {{same kind}}

REP(r_ping, union P12 { };)
@r_ping class P12 { };			// expected-error {{same kind}}
