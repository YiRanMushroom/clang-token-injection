// Converted from gcc/testsuite/g++.dg/token-injection/inject-queue-ns-targets.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.1 — queue_injection(ns, ts) targets: global, nested, alias, enclosing namespace, parent_of(entity); lookup is done from the target

#include <meta>

namespace A { namespace B {} }
namespace AB = A::B;

consteval {
  queue_injection(^^::, ^^{ constexpr int at_global = 1; });
  queue_injection(^^A::B, ^^{ constexpr int nested = 2; });
  // TODO(api): assumed a namespace alias is accepted and resolved (the paper
  // is silent on aliases, inline and anonymous namespaces).
  queue_injection(^^AB, ^^{ constexpr int via_alias = 3; });
}
static_assert(::at_global == 1 && A::B::nested == 2 && A::B::via_alias == 3);

// Lookup inside the injected tokens is done as if written in the target
// namespace, not where the consteval block stands.  §2.2 and §2.5 rely on
// this: unqualified `formatter` and `integral_constant` in a ^^std injection.
constexpr int where = 0;
namespace A { constexpr int where = 1; }
namespace Other {
  constexpr int where = 2;
  consteval { queue_injection(^^A, ^^{ constexpr int seen = where; }); }
}
static_assert(A::seen == 1);

// Injecting into an enclosing namespace of the block.
namespace Outer {
  namespace Inner {
    consteval { queue_injection(^^Outer, ^^{ constexpr int from_inner = 5; }); }
  }
  static_assert(from_inner == 5);
}

// §2.5: the target computed with parent_of(entity); the entity itself is
// carried into the tokens as \(r).
namespace lib {
  template <class T> struct wide { T hi, lo; };
  struct plain { int v; };
}
consteval void add_helpers(std::meta::info tmpl, std::meta::info cls) {
  queue_injection(parent_of(tmpl), ^^{
    template <class T>
    constexpr T sum(\(tmpl)<T> const& w) { return w.hi + w.lo; }
  });
  queue_injection(parent_of(cls), ^^{
    constexpr int value_of(\(cls) const& p) { return p.v; }
  });
}
consteval { add_helpers(^^lib::wide, ^^lib::plain); }
static_assert(parent_of(^^lib::value_of) == ^^lib);
static_assert(sum(lib::wide<int>{1, 2}) == 3);          // found by ADL in lib
static_assert(value_of(lib::plain{4}) == 4);

// A library-like namespace opened earlier and closed: `^^std`-style target
// with unqualified use of its own names (§2.2).
namespace mystd {
  template <class T> struct formatter;
  template <class T, T v> struct integral_constant { static constexpr T value = v; };
}
struct Config { int amount; };
consteval {
  queue_injection(^^mystd, ^^{
    template <>
    struct formatter<\(^^Config)> : integral_constant<int, 1> { };
  });
}
static_assert(mystd::formatter<Config>::value == 1);
