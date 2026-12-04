// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Decorator macros (T4-DEC step c; GCC decorators/decorator-macro.C without
// on_finalize): a consteval token_sequence m(token_sequence args, info
// target) after '@', with or without '!', gets the bracketed tokens and the
// entity when the decorators run; its expansion (decorators and attributes)
// takes its place and is expanded again.

#include <meta>

using namespace std::meta;
using seq = token_sequence;

consteval decorator_result same(info) { return keep(); }

struct Maker {
  int k;
  consteval decorator_result operator()(info p) const {
    return define_outside(^^{ constexpr int \(id(identifier_of(p), "_value")) = \(reflect_constant(k)); });
  }
};
consteval Maker make(int k) { return Maker{k}; }

consteval seq value_is(seq args, info) { return ^^{ @(make(\(args))) }; }

namespace ns {
  consteval seq twice(seq, info) { return ^^{ @same @same }; }
  template <int N>
  consteval seq add(seq, info target) {
    return ^^{ @(make(\(reflect_constant(N)) + \(reflect_constant
                                   ((int) identifier_of(target).size())))) };
  }
}
consteval seq nothing(seq, info) { return ^^{ }; }
consteval seq attrs(seq, info) { return ^^{ [[nodiscard]] @same }; }
consteval seq nested(seq args, info) { return ^^{ @value_is{\(args)} }; }

// A type with a braced-init-list stays a decorator object.
struct S {
  int x;
  consteval decorator_result operator()(info p) const {
    return define_outside(^^{ constexpr int \(id(identifier_of(p), "_value")) = \(reflect_constant(x)); });
  }
};

@value_is{1} int a();
@value_is!(2) int b();
@value_is[3] int c();
@ns::twice int d() { return 4; }
@ns::add<10> int e();              // 10 + size of "e"
@nothing int f() { return 6; }
@nothing{ ignored tokens } @same int g() { return 7; }
@attrs int h() { return 8; }
@nested{9} int i();
@S{.x = 10} int j();
static_assert(a_value == 1 && b_value == 2 && c_value == 3 && e_value == 11
              && i_value == 9 && j_value == 10);

// Classes run their decorators at the closing brace: the attributes of an
// expansion apply before the layout.
consteval seq packed(seq, info) { return ^^{ [[gnu::packed]] }; }
@packed struct P { char c; int i; };
static_assert(sizeof(P) == 1 + sizeof(int));

// Order: the expansion takes the place of its macro (o2 needs o1, o3 o2).
consteval decorator_result r1(info) {
  return define_outside(^^{ constexpr int o1 = 1; });
}
consteval decorator_result r2(info) {
  return define_outside(^^{ constexpr int o2 = o1 + 1; });
}
consteval decorator_result r3(info) {
  return define_outside(^^{ constexpr int o3 = o2 + 1; });
}
consteval seq order_m(seq, info) { return ^^{ @r2 }; }
@r1 @order_m{} @r3 constexpr int ordered() { return 0; }
static_assert(o3 == 3);

// The same with annotate, which acts at once (T4-ADD).
struct step { int n; };
consteval decorator_result s1(info p) {
  annotate(p, reflect_constant(step{1}));
  return keep();
}
consteval decorator_result s2(info p) {
  if (annotations_of(p).size() != 1) throw "s1 has not run";
  annotate(p, reflect_constant(step{2}));
  return keep();
}
consteval seq steps_m(seq, info) { return ^^{ @s2 }; }
@s1 @steps_m{} constexpr int stepped() { return 0; }
static_assert(annotations_of(^^stepped).size() == 2
              && extract<step>(annotations_of(^^stepped)[1]).n == 2);

// What a macro queues with queue_injection is define_outside.
consteval seq queues(seq, info) {
  queue_injection(^^{ constexpr int queued = 5; });
  return ^^{ };
}
@queues int k;
static_assert(queued == 5);

void use() {
  h(); // expected-warning {{ignoring return value}}
}

// Errors.
consteval seq mixed(seq, info) { return ^^{ }; }
consteval seq mixed(info) { return ^^{ }; }
@mixed{} int x1; // expected-error {{'mixed' names decorator macros and other functions}}
@same!{} int x2; // expected-error {{'same' is not a decorator macro}}
consteval seq again(seq, info) { return ^^{ @again }; }
@again int x3; // expected-error {{decorator macros nested more than 256 deep}}
consteval seq junk(seq, info) { return ^^{ int }; }
@junk int x4; // expected-error {{may contain only decorators and attributes}}

// The attributes of the expansions apply after all of them (GCC
// cp_decorators_expand_macros): a later macro does not see the annotation an
// earlier expansion brought.
consteval seq ann_one(seq, info) { return ^^{ [[=1]] }; }
consteval seq ann_count(seq, info t) {
  return ^^{ [[=\(reflect_constant((int)annotations_of(t).size() + 10))]] };
}
@ann_one @ann_count int x5;
static_assert(annotations_of(^^x5).size() == 2);
static_assert(extract<int>(annotations_of(^^x5)[0]) == 1);
static_assert(extract<int>(annotations_of(^^x5)[1]) == 10);
