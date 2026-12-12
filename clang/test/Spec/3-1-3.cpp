// recon/spec/behavior.md 3.1, example 3: twice!(3) + 1 means the (consteval { }) block, which reads as (3) * 2 + 1.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval seq twice_impl(seq receiver, seq args) {
  return ^^{ (\(args)) * 2 };
}
consteval twice!(...) = twice_impl;

// Added: one namespace for each of the three forms (they all declare x), and
// constexpr so that the values can be compared.
namespace call {
constexpr int x = twice!(3) + 1;
}
// means:
namespace means {
constexpr int x = (consteval { queue_injection(twice_impl(^^{ }, ^^{ 3 })); }) + 1;
}
// which the compiler reads as:
namespace reads_as {
constexpr int x = (3) * 2 + 1;
}
static_assert(call::x == 7 && means::x == 7 && reads_as::x == 7);
