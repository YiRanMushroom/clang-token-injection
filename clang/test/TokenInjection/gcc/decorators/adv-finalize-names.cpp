// Converted from gcc/testsuite/g++.dg/decorators/adv-finalize-names.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Adversarial round 1, rule 3 (reproducers 15, 17b): on_finalize adds only
// names not declared yet in the class or its bases: no new overload, no
// member that hides one of a base.
// dg2lit: was { dg-prune-output "in token sequence injected here" }

#include <meta>
using namespace std::meta;

consteval void add_int(info c) { queue_injection(c, ^^{ int f(int) const { return 1; } }); }
consteval decorator_result fin(info) { return on_finalize(^^add_int); }

// expected-error-re@-3 {{it would hide 'long int T1::f{{.}}long int{{.}} const' of its base 'T1'}}
// expected-error-re@-4 {{cannot add 'int T3::f{{.}}int{{.}} const' to the complete class 'T3': 'f' is already declared in it}}
// expected-error-re@-5 {{cannot add 'int Outer::Inner::f{{.}}int{{.}} const'}}
struct T1 { long f(long) const { return 2; } };
@fin struct T2 : T1 { };

@fin struct T3 { long f(long) const { return 2; } };

struct Outer {
  @fin struct Inner { long f(long) const { return 2; } };
};

// Two overloads of a new name in one addition: fine.
consteval void add_g(info c) { queue_injection(c, ^^{ constexpr int g(int) const { return 1; } constexpr int g(long) const { return 2; } }); }
consteval decorator_result fin_g(info) { return on_finalize(^^add_g); }
@fin_g struct T4 { };
static_assert(T4{}.g(1) == 1);
