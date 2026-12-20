// Converted from gcc/testsuite/g++.dg/decorators/adv-complete-add.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Adversarial round 1, rule 9 (reproducers 16, 17): what may be added to a
// complete class: non-virtual member functions that are not special,
// static data members, nested types, aliases, member templates (friend
// declarations stay allowed: KNOWN_ISSUES 564).  Anything else is an error.
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>
using namespace std::meta;

struct B { virtual int v() { return 0; } virtual ~B() = default; };

#define ADD(name, ...) \
  consteval void name##_m(info c) { queue_injection(c, ^^{ __VA_ARGS__ }); } \
  consteval decorator_result name(info) { return on_finalize(^^name##_m); }

ADD(a_ctor, \(id(identifier_of(c)))(int) { })
ADD(a_dtor, ~\(id(identifier_of(c)))() { })
ADD(a_copy, \(id(identifier_of(c)))& operator=(const \(id(identifier_of(c)))&) { return *this; })
ADD(a_virt, virtual int w() { return 1; })
ADD(a_over, int v() { return 1; })
ADD(a_field, int field;)
ADD(a_using, using B::v;)

@a_ctor struct C1 { };	// expected-error-re {{cannot add a constructor to the complete class {{.}}C1{{.}}}}
@a_dtor struct C2 { };	// expected-error {{cannot add a destructor}}
@a_copy struct C3 { };	// expected-error {{cannot add a copy assignment operator}}
@a_virt struct C4 { };	// expected-error {{cannot add a virtual function}}
@a_over struct C5 : B { };	// expected-error {{overrides a virtual function}}
@a_field struct C6 { };	// expected-error {{cannot add a non-static data member}}
@a_using struct C8 : B { };	// expected-error {{cannot add a using-declaration}}
// expected-note@*:* {{is complete since its definition}}

C1 c1;				// no late errors
C2 c2;
