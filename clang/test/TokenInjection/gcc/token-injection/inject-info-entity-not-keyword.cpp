// Converted from gcc/testsuite/g++.dg/token-injection/inject-info-entity-not-keyword.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2 — \(^^int) is the type int, not the keyword `int`; \(^^std::vector<int>) is one token, not the tokens of its spelling

#include <meta>
#include <vector>

// A type token combines with cv-qualifiers like any type-name...
consteval { queue_injection(^^{ const \(^^int) ok = 1; }); }
static_assert(ok == 1);

// ...but not with other simple type specifiers, as the keyword would.
// clang: errors in injected tokens are reported at the injection site (the
// spelling is an "expanded from here" note).
constexpr auto bad_unsigned = ^^{ unsigned \(^^int) u = 1; };
consteval { queue_injection(bad_unsigned); }                    // expected-note {{injected here}} expected-error {{'type-name' cannot be signed or unsigned}}

constexpr auto bad_long = ^^{ long \(^^int) l = 1; };
consteval { queue_injection(bad_long); }                        // expected-note {{injected here}} expected-error {{'long type-name' is invalid}}

// One token: nothing can be appended to "the template-argument-list".
constexpr auto vec = ^^{ \(^^std::vector<int>) };
// DECISION NEEDED: how artificial tokens compare and count
// The paper defines == and size() but not for entity tokens.  Assumed: one
// token, equal to another entity token for the same entity, never equal to
// written tokens.
static_assert(vec.size() == 1);
static_assert(vec == ^^{ \(^^std::vector<int>) });
static_assert(vec != ^^{ std::vector<int> });
static_assert(^^{ \(^^int) } != ^^{ int });
