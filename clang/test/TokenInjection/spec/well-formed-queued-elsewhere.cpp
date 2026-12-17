// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// Spec 2.7: of the tokens is_well_formed checks nothing remains; what a
// consteval block or a macro in them queues into another namespace is
// dropped (review M22). The injection of the same tokens is a reading of its
// own (0.1): the macro runs again, and what it queues takes effect.

#include <meta>
using namespace std::meta;
using seq = token_sequence;

namespace counter {}
namespace counter2 {}
consteval seq once(seq, seq) {
  queue_injection(^^counter, ^^{ constexpr int ran = 1; });
  return ^^{ 2 };
}
consteval two!(...) = once;

consteval { if (!is_well_formed(^^{ int v1 = two!(); })) throw 1; }
consteval {
  if (!is_well_formed(^^{ consteval { queue_injection(^^counter2, ^^{ int ran = 1; }); } }))
    throw 1;
}
static_assert(members_of(^^counter, access_context::unchecked()).size() == 0);
static_assert(members_of(^^counter2, access_context::unchecked()).size() == 0);

consteval {
  auto t = ^^{ constexpr int v = two!(); };
  if (is_well_formed(t))
    queue_injection(t);
}
static_assert(v == 2 && counter::ran == 1);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
