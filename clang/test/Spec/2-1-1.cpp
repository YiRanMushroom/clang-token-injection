// recon/spec/behavior.md 2.1, example 1: queued tokens are put at the position of the block, in the order of the calls.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval {
  queue_injection(^^{ constexpr int first = 1; });
  queue_injection(^^{ constexpr int second = first + 1; });
}
// is the same as writing:
//   constexpr int first = 1;
//   constexpr int second = first + 1;
static_assert(second == 2);          // OK
