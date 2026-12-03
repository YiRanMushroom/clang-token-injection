// Converted from gcc/testsuite/g++.dg/token-injection/inject-queue-ns-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §4.1 — queue_injection(target_ns, ts): the first argument must reflect a namespace, the second is a token sequence

#include <meta>

namespace N {}
struct S {};  // expected-note {{'S' defined here}}
template <class T> struct T1 {};

// TODO(diag): assumed an uncaught std::meta::exception from the call (as other
// <meta> functions report a bad argument), reported at the consteval block.
consteval { queue_injection(^^S, ^^{ int x; }); }          // expected-error {{'S' is complete; only its own decorators can still add to it}}
consteval { queue_injection(^^int, ^^{ int x; }); }        // expected-error {{}}
consteval { queue_injection(^^T1, ^^{ int x; }); }         // expected-error {{}}
consteval { queue_injection(std::meta::info{}, ^^{ int x; }); }   // expected-error {{}}

// Type errors: no overload takes these.
// clang: the block, whose body is invalid, is an error too.
consteval { queue_injection(^^{ }, ^^{ int x; }); }        // expected-error 2 {{}}
consteval { queue_injection(^^N, ^^int); }                 // expected-error 2 {{}}

// Ill-formed tokens are diagnosed at injection.
// clang: errors in injected tokens are reported at the injection site.
constexpr auto bad = ^^{ int y = ; };
consteval { queue_injection(^^N, bad); }                    // expected-error {{expected expression}} expected-note {{injected here}}

// Namespace-scope injection takes declarations only.
constexpr auto stmt = ^^{ 1 + 2; };
consteval { queue_injection(^^N, stmt); }                   // expected-error {{expected unqualified-id}} expected-note {{injected here}}
