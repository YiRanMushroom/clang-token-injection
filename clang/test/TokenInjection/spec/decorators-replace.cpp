// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec chapter 11: replace and discard.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// 11.1 What happens.
consteval decorator_result empty(info c) {
  return replace(^^{ struct \(id(identifier_of(c))) { }; });
}
@empty struct N {
  int ignored;
  void f() { this is never parsed }
};
static_assert(nonstatic_data_members_of(^^N, access_context::unchecked()).size() == 0);

consteval decorator_result r1(info) { return replace(^^{ struct Other { }; }); }
@r1 struct X { };                                    // expected-error {{}}
consteval decorator_result r2(info) { return replace(^^{ struct Y { }; int extra; }); }
@r2 struct Y { int gone; };
int use_extra = extra + sizeof(Y);
static_assert(sizeof(Y) == 1);

// 11.2 What goes over to the new entity.
consteval decorator_result count(info c) {
  int n = nonstatic_data_members_of(c, access_context::unchecked()).size();
  return add_members(^^{ static constexpr int n = \(reflect_constant(n)); });
}
consteval decorator_result log_it(info c) {
  return define_outside(^^{ constexpr int logged = \(reflect_constant(annotations_of(c).size())); });
}
consteval decorator_result note(info c) { annotate(c, reflect_constant(1)); return on_finalize(^^log_it); }
@note @empty @count struct D { int a, b; };
static_assert(D::n == 0);
static_assert(logged == 1);
static_assert(annotations_of(^^D).size() == 1);

// Decorators in the tokens run after those written after the replacing one.
consteval decorator_result mark(info c) {
  return add_members(^^{ static constexpr int order = \(reflect_constant(static_data_members_of(c, access_context::unchecked()).size())); });
}
consteval decorator_result first(info c) {
  return add_members(^^{ static constexpr int first_at = \(reflect_constant(static_data_members_of(c, access_context::unchecked()).size())); });
}
consteval decorator_result rx(info c) {
  return replace(^^{ @mark struct \(id(identifier_of(c))) { }; });
}
@rx @first struct RX { };
static_assert(RX::first_at == 0 && RX::order == 1);

// Members of the old class: their decorators' work is dropped.
consteval decorator_result outside_m(info) { return define_outside(^^{ int from_member; }); }
@empty struct DM { @outside_m int m; };
int fm = from_member;                                // expected-error {{undeclared identifier}}

// 11.3 Who may replace, and when.
struct Fwd;
@empty struct Fwd { };                               // expected-error {{}}


consteval decorator_result r3(info) {
  return replace(^^{ struct Z { }; }).with_next(add_members(^^{ int v; }));
}
@r3 struct Z { };                                    // expected-error {{}}
consteval decorator_result r4(info) {
  return replace(^^{ struct Z4 { }; }).with_next(define_outside(^^{ int z4_out; }));
}
@r4 struct Z4 { };
int z4 = z4_out;

// 11.4 What the replacing tokens may contain.
consteval decorator_result rs(info f) { return replace(^^{ int f(); }); }
struct M {
  @rs static int f();
};
static_assert(!is_static_member(^^M::f));
consteval decorator_result rpriv(info) { return replace(^^{ private: int m; }); }
struct A {
  @rpriv int m;
  int after;
};
int am = A{}.after;                                  // expected-error {{private member}}

consteval decorator_result strip_final(seq decl) {
  if (decl != ^^{ struct Z5 final { }; }) throw 1;
  return replace(^^{ struct Z5 { }; });
}
consteval decorator_result late2(info c) {
  return replace(^^{ @strip_final struct Z5 final { }; });
}
@late2 struct Z5 { };
static_assert(!__is_final(Z5));

void block() {
  @empty struct L { int x; };
  static_assert(sizeof(L) == 1);
}

consteval decorator_result again(info c) { return replace(^^{ @again struct R { }; }); }
@again struct R { };                                 // expected-error {{256}}

// 11.5 discard.
consteval decorator_result alias_old(info c) {
  return define_outside(^^{ using Old = \(c); }).with_next(discard());
}
@alias_old struct B { int v; };
struct B : Old { };
static_assert(B{}.v == 0);

consteval decorator_result dis(info) { return discard(); }
struct C { @dis int data; };                         // expected-error {{}}
@dis namespace ns { }                                // expected-error {{}}
struct C2 { @dis static int s; @dis void g(); };
int c2 = C2::s;                                      // expected-error {{no member named 's'}}

consteval decorator_result rep(info c) {
  return replace(^^{ struct DR { int k; }; });
}
@dis @rep struct DR { };
struct DR { };
