// recon/spec/behavior.md 3.2, example 4: @std::meta::macro on a static member function: the macro belongs to the class.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

struct M {
  @std::meta::macro static consteval seq m(seq, seq);
};
// Added: the definition of the implementation.
consteval seq M::m(seq, seq args) { return ^^{ (\(args)) + 40 }; }
// Changed for the check: constexpr.
constexpr int b = M::m!(1);                    // OK
static_assert(b == 41);
