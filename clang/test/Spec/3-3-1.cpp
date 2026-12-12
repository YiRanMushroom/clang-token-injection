// recon/spec/behavior.md 3.3, example 1: args is everything between the brackets of the call, as written; round, square and curly brackets are interchangeable.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: twice (3.1) and show; each compares its args with the tokens the
// comment of the example gives, and each call is wrapped in a static_assert.
consteval seq twice_impl(seq receiver, seq args) {
  if (args != ^^{ 1 + 2 }) throw "args";
  return ^^{ (\(args)) * 2 };
}
consteval twice!(...) = twice_impl;
consteval seq show_impl(seq receiver, seq args) {
  return args == ^^{ a, b; int c } ? ^^{ true } : ^^{ false };
}
consteval show!(...) = show_impl;

static_assert(6 ==
twice!(1 + 2)          // args = `1 + 2`
);
static_assert(6 ==
twice![1 + 2]          // the same
);
static_assert(6 ==
twice!{1 + 2}          // the same
);
static_assert(
show!(a, b; int c)     // args = `a, b; int c`   (it need not be C++; brackets inside must pair up)
);
