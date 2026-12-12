// recon/spec/behavior.md 3.1, example 2: the call r.m!(a), receiver included, means a (consteval { }) block that queues impl(^^{ r }, ^^{ a }).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: an implementation whose result shows both of its arguments, the
// macro m of the text, and r and a.
consteval seq impl(seq receiver, seq args) { return ^^{ (\(receiver)).v * 10 + (\(args)) }; }
consteval m!(this auto&&, ...) = impl;
struct R { int v; };
constexpr R r{4};
constexpr int a = 2;

constexpr int by_call = r.m!(a);
constexpr int by_block =
(consteval { queue_injection(impl(^^{ r }, ^^{ a })); })
;
static_assert(by_call == 42 && by_block == 42);
