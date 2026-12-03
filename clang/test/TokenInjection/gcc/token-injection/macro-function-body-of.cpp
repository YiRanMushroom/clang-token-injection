// Converted from gcc/testsuite/g++.dg/token-injection/macro-function-body-of.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// function_body_of for a function defined by the expansion of a macro at
// namespace scope, as for one defined by queue_injection (combination
// test round 2).
#include <meta>
using seq = std::meta::token_sequence;
consteval seq m_body(seq, seq a) { return ^^{ int gen(int x) { return x + \(a); } }; }
consteval seq m_body2(seq, seq) { return ^^{ int gen2(int x) { return x + 1; } }; }
consteval seq m_body3(seq, seq a) { return ^^{ int \(a)(int x) { return x + 1; } }; }

m_body2!()
static_assert(body_tokens_of(function_body_of(^^gen2)) == ^^{ { return x + 1; } });
m_body3!(gen3)
static_assert(body_tokens_of(function_body_of(^^gen3)) == ^^{ { return x + 1; } });
m_body!(3)
static_assert(body_tokens_of(function_body_of(^^gen)).size() == 7);
consteval { std::meta::queue_injection(^^{ int gen4(int x) { return x; } }); }
static_assert(body_tokens_of(function_body_of(^^gen4)) == ^^{ { return x; } });
