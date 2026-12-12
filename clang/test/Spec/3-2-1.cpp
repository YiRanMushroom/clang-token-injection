// recon/spec/behavior.md 3.2, example 1: @std::meta::macro on a consteval function declares the macro of the same name.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: one namespace for each of the two forms (both define twice).
namespace decorated {
@std::meta::macro
consteval seq twice(seq receiver, seq args) { return ^^{ (\(args)) * 2 }; }
static_assert(twice!(3) == 6);
}

// the same as:
namespace written {
consteval seq twice(seq receiver, seq args) { return ^^{ (\(args)) * 2 }; }
consteval twice!(...) = twice;
static_assert(twice!(3) == 6);
}
