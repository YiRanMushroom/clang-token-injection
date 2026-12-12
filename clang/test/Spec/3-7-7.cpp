// recon/spec/behavior.md 3.7, example 7: names in the inserted tokens are looked up as in any template.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

constexpr int pick_fn(long) { return 1; }       // changed for the check: constexpr
@std::meta::macro consteval seq call_pick(seq, seq a) { return ^^{ pick_fn(\(a)) }; }

template <class T>
constexpr int u(T) { return call_pick!(1); }

constexpr int pick_fn(int) { return 2; }   // declared after the template
constexpr int r1 = u(0);                   // 1: pick_fn(int) was not visible when u was defined
static_assert(r1 == 1);
