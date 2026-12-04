// Converted from gcc/testsuite/g++.dg/decorators/replace-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::replace: errors.

#include <meta>

using namespace std::meta;

// No declaration of the same name and kind first in the tokens.
consteval decorator_result wrong_name(info) { return replace(^^{ struct Other { }; }); }
@wrong_name struct W { };	// expected-error {{the tokens of 'replace' must begin with a declaration of 'W' of the same kind}}

consteval decorator_result wrong_kind(info c) { return replace(^^{ int \id(identifier_of(c)); }); }
@wrong_kind struct K { };	// expected-error {{the tokens of 'replace' must begin with a declaration of 'K' of the same kind}}

// Combined with an operation that needs the old entity.
consteval decorator_result rep_add(info c) {
  return replace(^^{ struct \id(identifier_of(c)) { }; }).with_next(add_members(^^{ int x; }));
}
@rep_add struct RA { };		// expected-error {{'replace' cannot be combined with 'add_members' in one result}}

consteval decorator_result rep_dis(info c) {
  return replace(^^{ struct \id(identifier_of(c)) { }; }).with_next(discard());
}
@rep_dis struct RD { };		// expected-error {{'replace' cannot be combined with 'discard' in one result}}

// A replacement that carries the replacing decorator again.
consteval decorator_result self_again(info c) {
  return replace(^^{ @self_again struct \id(identifier_of(c)) { }; });
}
@self_again struct Loop { };	// expected-error {{'replace' replaced 'Loop' more than 256 times in a row}}

// Declared before: the earlier declaration could have been used.
struct Fwd;
Fwd* use_fwd;
consteval decorator_result again(info c) { return replace(^^{ struct \id(identifier_of(c)) { }; }); }
// clang: names the entity without its kind or type.
@again struct Fwd { };		// expected-error {{cannot replace 'Fwd': it was declared before this declaration}}

int f(int);			// expected-note {{earlier declaration of 'f'}}
consteval decorator_result fn_again(info fn) { return replace(^^{ long \id(identifier_of(fn))(long); }); }
@fn_again int f(int x) { return x; }	// expected-error {{cannot replace 'f': it was declared before this declaration}}

// Only a decorator's own result: not a hook's.
consteval decorator_result late(info c) { return replace(^^{ struct \id(identifier_of(c)) { }; }); }
consteval decorator_result queue_late(info) { return on_finalize(^^late); }
@queue_late struct H { };	// expected-error {{a metafunction run by 'on_finalize' may return only}}

// A member decorator of a class template runs on each specialization
// while it is instantiated: it may replace the member there (Replace at
// instantiation; the errors are in inst-replace-neg.C).
// clang: not implemented yet (T4-REPLACE slice (c)); the case is restored
// with it.
// consteval decorator_result rep_member(info m) { return replace(^^{ long \id(identifier_of(m)); }); }
// template <class T> struct TM { @rep_member int x; };
// TM<int> tmi;
// static_assert(__is_same(decltype(tmi.x), long));

// dg2lit: was { dg-prune-output "in 'constexpr' expansion" }
// dg2lit: was { dg-prune-output "in token sequence injected here" }
// dg2lit: was { dg-prune-output "skipping .* macro expansions" }
