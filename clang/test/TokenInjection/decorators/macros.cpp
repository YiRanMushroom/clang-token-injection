// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Macros after '@' (spec 13.3): '@m{args}' is the macro call 'm!{args}'
// written at that place; the '!' may be left out. The tokens it returns
// stand in front of the declaration, before any decorator runs.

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

@std::meta::macro consteval seq value_is(seq, seq args) { return ^^{ @(make(\(args))) }; }
namespace ns {
  @std::meta::macro consteval seq twice(seq, seq) { return ^^{ @same @same }; }
  template <int N> consteval seq add(seq, seq) { return ^^{ @(make(\(reflect_constant(N)))) }; }
  template <int N> consteval add!(...) = add<N>;
}
@std::meta::macro consteval seq nothing(seq, seq) { return ^^{ }; }
@std::meta::macro consteval seq attrs(seq, seq) { return ^^{ [[nodiscard]] @same }; }
@std::meta::macro consteval seq nested(seq, seq args) { return ^^{ @value_is{\(args)} }; }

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
@ns::add<10> int e();
@nothing int f() { return 6; }
@nothing{ ignored tokens } @same int g() { return 7; }
@attrs int h() { return 8; }
@nested{9} int i();
@S{.x = 10} int j();
static_assert(a_value == 1 && b_value == 2 && c_value == 3 && e_value == 10
              && i_value == 9 && j_value == 10);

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
@std::meta::macro consteval seq order_m(seq, seq) { return ^^{ @r2 }; }
@r1 @order_m{} @r3 constexpr int ordered() { return 0; }
static_assert(o3 == 3);

void use() {
  h(); // expected-warning {{ignoring return value}}
}

// Errors.
@same!{} int x2;                     // expected-error {{there is no macro 'same!'}}
@std::meta::macro consteval seq again(seq, seq) { return ^^{ @again }; }
@again int x3;                       // expected-error {{nested}}
@std::meta::macro consteval seq junk(seq, seq) { return ^^{ int }; }
@junk int x4;                        // expected-error {{cannot combine}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
