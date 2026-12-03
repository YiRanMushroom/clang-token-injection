// Converted from gcc/testsuite/g++.dg/token-injection/inject-ill-formed.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.11 — ill-formed tokens are diagnosed at injection, at the offending token inside the literal, with a pointer back to the injection

#include <meta>

// Writing this is fine; nothing is checked yet.
constexpr auto bad_decl = ^^{ int x = no_such_name; };
constexpr auto incomplete = ^^{ int y };
constexpr auto not_a_decl = ^^{ + + };

// TODO(diag): assumed shape is an error located on the offending token inside
// the literal (as the paper's Clang output shows) plus a note "in token
// sequence injected here" on the queue_injection call (milestone M3:
// 注入位置诊断链).
// clang: errors in injected tokens are reported at the injection site (the
// spelling is an "expanded from here" note); Clang's wording.
struct A {
  consteval { queue_injection(bad_decl); }      // expected-note {{injected here}} expected-error {{use of undeclared identifier 'no_such_name'}}
};
struct B {
  consteval { queue_injection(incomplete); }    // expected-note {{injected here}} expected-error {{expected ';' at end of declaration list}}
};
struct C {
  consteval { queue_injection(not_a_decl); }    // expected-note {{injected here}} expected-error {{expected member name or ';' after declaration specifiers}}
};
