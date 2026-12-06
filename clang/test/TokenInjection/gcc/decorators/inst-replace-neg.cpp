// Converted from gcc/testsuite/g++.dg/decorators/inst-replace-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Replace at instantiation: errors.

#include <meta>

using namespace std::meta;

// A whole specialization cannot be discarded.
consteval decorator_result dis(info) { return discard(); }
consteval decorator_result h_dis(info) { return on_instantiation(^^dis); }
@h_dis template <class T> struct D { };		// expected-error {{'discard' does not apply to 'D<int>': a specialization of a class template is not a bound name}}
D<int> d;

// The tokens must be one class definition named like the template.
consteval decorator_result bad_name(info) { return replace(^^{ struct Other { }; }); }	// expected-error {{must be named 'N'}}
consteval decorator_result h_name(info) { return on_instantiation(^^bad_name); }
@h_name template <class T> struct N { };
N<int> n;

consteval decorator_result not_class(info) { return replace(^^{ int U; }); }	// expected-error {{must be a class definition}}
consteval decorator_result h_nc(info) { return on_instantiation(^^not_class); }
@h_nc template <class T> struct U { };	
U<int> u;

consteval decorator_result as_union(info) { return replace(^^{ union W { int a; }; }); }	// expected-error {{must define a class, as}}
consteval decorator_result h_union(info) { return on_instantiation(^^as_union); }
@h_union template <class T> struct W { };
W<int> w;

consteval decorator_result more(info) { return replace(^^{ struct M { }; int after; }); }	// expected-error {{continue after the class definition}}
consteval decorator_result h_more(info) { return on_instantiation(^^more); }
@h_more template <class T> struct M { };
M<int> m;

// Combined with add_members.
consteval decorator_result rep_add(info) {
  return replace(^^{ struct RA { }; }).with_next(add_members(^^{ int x; }));
}
consteval decorator_result h_ra(info) { return on_instantiation(^^rep_add); }
@h_ra template <class T> struct RA { };		// expected-error {{'replace' cannot be combined with 'add_members' in one result}}
RA<int> ra;

// A replacement that carries a replacing decorator: the 256 limit.
consteval decorator_result again(info) { return replace(^^{ @again struct L { }; }); }
consteval decorator_result h_again(info) { return on_instantiation(^^again); }
@h_again template <class T> struct L { };	// expected-error {{'replace' replaced 'L<int>' more than 256 times in a row}}
L<int> l;

// A member: the tokens must declare a member of the same name and kind.
consteval decorator_result rep_kind(info m) { return replace(^^{ int \(id(identifier_of(m))) () { return 0; } }); }
template <class T> struct TM { @rep_kind int x; };	// expected-error {{the tokens of 'replace' must begin with a declaration of 'x' of the same kind}}
TM<int> tmi;

// Function templates: a decorator after the template-head runs on each
// specialization; only the body can change there.
consteval decorator_result rep_fn(info f) { return replace(^^{ int g (int) { return 0; } }); }
template <class T> @rep_fn int g (T) { return 1; }	// expected-error {{'replace' does not apply to 'int g(T) [with T = int]', a specialization of a function template: at its instantiation only its body can change ('set_body'); to replace the template itself, return 'replace' from a decorator before its template-head}}
int gi = g (1);

consteval decorator_result dis_fn(info) { return discard(); }
template <class T> @dis_fn int h (T) { return 1; }	// expected-error {{'discard' does not apply to 'int h(T) [with T = int]', a specialization of a function template}}
int hi = h (1);

// dg2lit: was { dg-prune-output "in 'constexpr' expansion" }
// dg2lit: was { dg-prune-output "in token sequence injected here" }
// dg2lit: was { dg-prune-output "skipping .* macro expansions" }
// dg2lit: was { dg-prune-output "required from here" }
