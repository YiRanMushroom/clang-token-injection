// Converted from gcc/testsuite/g++.dg/token-injection/inject-info-entity-positions.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — a bare \(r) with r a reflection is a token that IS the entity: type-name, template-name, member after `.`, nested-name-specifier head, expression
// The paper never writes [:\(r):].  Uses shown in the paper: `\(r) (*f)(...)`
// (§2.1), `object.\(nsdm)` (§2.2), `formatter<\(ty)>` (§2.2), `\(tmpl)<Ts...>`
// (§2.5), `\(CT)::should_continue` (§3.5).

#include <meta>
#include <type_traits>

template <class T> struct Box { T v; static constexpr int tag = 7; };
struct P { int x; int y; static constexpr int k = 9; };
constexpr int forty_two = 42;
constexpr int twice(int v) { return 2 * v; }
namespace NS { constexpr int inner = 5; }

consteval {
  std::meta::info ty = ^^long;
  std::meta::info tmpl = ^^Box;
  std::meta::info mem = ^^P::y;

  // type-name, in a decl-specifier-seq, a trailing return type, a template
  // argument and a parameter
  queue_injection(^^{ constexpr \(ty) a = 1; });
  queue_injection(^^{ constexpr auto a2() -> \(ty) { return 2; } });
  queue_injection(^^{ constexpr Box<\(ty)> a3{3}; });
  queue_injection(^^{ constexpr int a4(\(ty) const& p) { return static_cast<int>(p); } });

  // template-name followed by a template-argument-list
  queue_injection(^^{ constexpr \(tmpl)<int> b{2}; });

  // non-static data member after `.` and `->`
  queue_injection(^^{ constexpr int c = P{3, 4}.\(mem); });
  queue_injection(^^{ constexpr int c2(P const* p) { return p->\(mem); } });

  // head of a nested-name-specifier (a class type, a specialization)
  queue_injection(^^{ constexpr int d = \(^^P)::k; });
  queue_injection(^^{ constexpr int d2 = \(^^Box<char>)::tag; });

  // expression: a variable, a function
  queue_injection(^^{ constexpr int e = \(^^forty_two) + 1; });
  queue_injection(^^{ constexpr int e2 = \(^^twice)(4); });

  // TODO(api): a namespace reflection as the head of a nested-name-specifier
  // is not shown in the paper; assumed to work like a type.
  queue_injection(^^{ constexpr int f = \(^^NS)::inner; });
}

static_assert(std::is_same_v<decltype(a), const long> && a == 1);
static_assert(std::is_same_v<decltype(a2()), long>);
static_assert(std::is_same_v<decltype(a3), const Box<long>>);
static_assert(a4(5L) == 5);
static_assert(std::is_same_v<decltype(b), const Box<int>> && b.v == 2);
static_assert(c == 4);
constexpr P pobj{1, 6};
static_assert(c2(&pobj) == 6);
static_assert(d == 9 && d2 == 7);
static_assert(e == 43 && e2 == 8);
static_assert(f == 5);

// The entity is fixed when the literal is evaluated: names declared at the
// injection point do not capture it.
namespace Shadow {
  struct P { static constexpr int k = -1; };
  constexpr int forty_two = 0;
  consteval {
    queue_injection(^^{ constexpr int g = \(^^::P)::k + \(^^::forty_two); });
  }
  static_assert(g == 51);
}
