// Converted from gcc/testsuite/g++.dg/token-injection/inject-queue-outside-consteval-block.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §4.1 — queue_injection with no enclosing consteval block
// DECISION NEEDED: queue_injection outside a consteval block (and outside a hook)
// "Into the current context" is all the paper says.  The paper calls it from
// consteval blocks and from annotation hooks only.  The project ties the
// queue to a consteval block (or a hook call), so any other constant
// evaluation has nowhere to inject.  Assumed: error.

#include <meta>

// clang: each evaluation is an error, the reason a note (in <meta>).
consteval int queue_it() {
  queue_injection(^^{ int from_initializer; });
  return 0;
}

constexpr int a = queue_it();                 // expected-error {{must be initialized by a constant expression}} expected-note-re@*:* {{{{.}}queue_injection{{.}} not evaluated from {{.}}consteval{{.}} block}}
static_assert(queue_it() == 0);               // expected-error {{}} expected-note-re@*:* {{{{.}}queue_injection{{.}} not evaluated from {{.}}consteval{{.}} block}}
// clang: the bound makes a variable length array (an extension warning).
int arr[queue_it() + 1];                      // expected-error 2 {{}} expected-warning {{variable length arrays}}
