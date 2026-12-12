// recon/spec/behavior.md 2.1, example 2: nothing is injected while the block is still running.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval {
  queue_injection(^^{ constexpr int q = 1; });
  constexpr int r = q;               // expected-error {{use of undeclared identifier 'q'}}
}
