// Converted from gcc/testsuite/g++.dg/token-injection/inject-ill-formed.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.11 — ill-formed tokens are diagnosed at injection, at the offending token inside the literal, with a pointer back to the injection

#include <meta>

// Writing this is fine; nothing is checked yet.
constexpr auto bad_decl = ^^{ int x = no_such_name; };  // expected-error {{}}
constexpr auto incomplete = ^^{ int y };                // expected-error {{}}
constexpr auto not_a_decl = ^^{ + + };                  // expected-error {{}}

// TODO(diag): assumed shape is an error located on the offending token inside
// the literal (as the paper's Clang output shows) plus a note "in token
// sequence injected here" on the queue_injection call (milestone M3:
// 注入位置诊断链).
struct A {
  consteval { queue_injection(bad_decl); }      // expected-note {{injected here}}
};
struct B {
  consteval { queue_injection(incomplete); }    // expected-note {{injected here}}
};
struct C {
  consteval { queue_injection(not_a_decl); }    // expected-note {{injected here}}
};
