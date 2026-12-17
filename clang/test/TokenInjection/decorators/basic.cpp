// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// Decorators '@d declaration' (T4-DEC): d(^^entity) runs on the real entity
// while it is open and returns a std::meta::decorator_result whose operations
// take effect at once (GCC "Decorators on the open entity").

#include <meta>

using namespace std::meta;

// Classes: at the '}', before completion; add_members parses at once.
consteval decorator_result fixed(info) {
  return add_members(^^{
    int x = 1;
    int y = 2;
    constexpr int sum() const { return x + y; }
  });
}
@fixed struct Point { };
static_assert(sizeof(Point) == 2 * sizeof(int));
static_assert(Point{3, 4}.sum() == 7);

// The class is open: its written members are visible.
consteval decorator_result with_count(info cls) {
  int n = nonstatic_data_members_of(cls, access_context::unchecked()).size();
  return add_members(^^{ static constexpr int count = \(reflect_constant(n)); });
}
@with_count struct Pair { int a; double b; };
static_assert(Pair::count == 2);

// Added members after the class's last access: private for 'class'.
consteval decorator_result counter(info) {
  return add_members(^^{
      int n = 0;
    public:
      constexpr int value() const { return n; }
  });
}
@counter class Counter { };
static_assert(Counter{}.value() == 0);

// Written order: @a @b runs a, then b, and b sees what a added.
consteval decorator_result add_one(info) {
  return add_members(^^{ int one; });
}
consteval decorator_result add_count(info cls) {
  int n = nonstatic_data_members_of(cls, access_context::unchecked()).size();
  return add_members(^^{ static constexpr int seen = \(reflect_constant(n)); });
}
@add_one @add_count struct Ordered { int zero; };
static_assert(Ordered::seen == 2);
@add_count @add_one struct Reversed { int zero; };
static_assert(Reversed::seen == 1);

// define_outside: after the declaration, in the enclosing namespace; a chain
// with with_next.
consteval decorator_result with_factory(info cls) {
  return add_members(^^{ int v = 7; })
      .with_next(define_outside(^^{
        constexpr \(cls) \(id("make_", identifier_of(cls)))() { return {}; }
      }));
}
@with_factory struct Widget { };
static_assert(make_Widget().v == 7);

namespace target {}
consteval decorator_result into_target(info) {
  return define_outside(^^{ constexpr int there = 3; }, ^^target);
}
@into_target struct Somewhere { };
static_assert(target::there == 3);

// Functions: a definition before its body, a declaration after it.
consteval decorator_result define_it(info f) {
  return define_outside(^^{ int \(id(identifier_of(f)))() { return 5; } });
}
@define_it int declared();
static_assert(__is_same(decltype(declared), int()));

consteval decorator_result keep_it(info) { return keep(); }
@keep_it int defined() { return 6; }

// Variables: before the initializer.
consteval decorator_result note_var(info v) {
  return define_outside(^^{ constexpr bool \(id(identifier_of(v), "_seen")) = true; });
}
@note_var constexpr int answer = 42;
static_assert(answer == 42 && answer_seen);

// Members: after the member-declaration; define_outside waits for the
// outermost class.
struct Outer {
  @note_var static constexpr int member = 1;
  struct Inner {
    @note_var int field;
  };
};
static_assert(member_seen && field_seen);

// Decorator grammar: qualified names, template arguments, one call, an
// object, a parenthesized expression.
namespace ns {
  consteval decorator_result same(info) { return keep(); }
  template <int N>
  consteval decorator_result value(info p) {
    return define_outside(^^{ constexpr int \(id(identifier_of(p), "_v")) = \(reflect_constant(N)); });
  }
  struct Maker {
    int k;
    consteval decorator_result operator()(info p) const {
      return define_outside(^^{ constexpr int \(id(identifier_of(p), "_k")) = \(reflect_constant(k)); });
    }
  };
  consteval Maker make(int k) { return Maker{k}; }
}
@ns::same @::ns::same struct G1 {};
@ns::value<3> struct G2 {};
static_assert(G2_v == 3);
@ns::make(4) struct G3 {};
static_assert(G3_k == 4);
@ns::Maker{5} struct G4 {};
static_assert(G4_k == 5);
@(ns::value<1 + 5>) struct G5 {};
static_assert(G5_v == 6);
[[maybe_unused]] @ns::same [[maybe_unused]] int attrs_around;

// queue_injection in a decorator: into its own class, add_members; without a
// target, define_outside.
consteval decorator_result queues(info cls) {
  queue_injection(cls, ^^{ int queued = 9; });
  queue_injection(^^{ constexpr int outside_queued = 10; });
  return keep();
}
@queues struct Queued { };
static_assert(Queued{}.queued == 9 && outside_queued == 10);

// Namespaces and aliases.
consteval decorator_result name_it(info e) {
  return define_outside(^^{ constexpr bool \(id(identifier_of(e), "_named")) = true; });
}
@name_it namespace space {}
@name_it using alias = int;
static_assert(space_named && alias_named);

// Block scope.
int local() {
  @fixed struct L {};
  return L{}.sum();
}

// '@' is a token in token sequences too: a decorated declaration can be
// injected.
consteval { queue_injection(^^{ @fixed struct FromLiteral {}; }); }
static_assert(FromLiteral{}.sum() == 3);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -fdecorators -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify %s
