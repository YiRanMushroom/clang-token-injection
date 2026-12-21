// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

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
struct C { @dis int data; };                         // removed: C is empty
@dis namespace ns { }                                // expected-error {{}}
struct C2 { @dis static int s; @dis void g(); };
int c2 = C2::s;                                      // expected-error {{no member named 's'}}

consteval decorator_result rep(info c) {
  return replace(^^{ struct DR { int k; }; });
}
@dis @rep struct DR { };
struct DR { };

// 11.2: members a decorator before the replacing one added are in the
// declaration that is replaced: constify copies them, rep_q1 drops them.
consteval decorator_result am_extra(info) { return add_members(^^{ int extra {}; }); }
consteval decorator_result rep_q1(info) { return replace(^^{ struct Q1 { }; }); }
consteval decorator_result constify(info c) {
  seq body;
  for (info m : nonstatic_data_members_of(c, access_context::unchecked()))
    body = body + ^^{ const \(type_of(m)) \(id(identifier_of(m))) {}; };
  return replace(^^{ struct \(id(identifier_of(c))) { \(body) }; });
}
@am_extra @constify struct CA { int v; };
static_assert(nonstatic_data_members_of(^^CA, access_context::unchecked()).size() == 2);
static_assert(__is_same(decltype(CA::v), const int) && __is_same(decltype(CA::extra), const int));
@am_extra @rep_q1 struct Q1 { };
static_assert(nonstatic_data_members_of(^^Q1, access_context::unchecked()).size() == 0);

// 11.1: an enumeration replaced by an enumeration, a concept by a concept,
// a friend function by a friend function.
consteval decorator_result re(info) { return replace(^^{ enum class E { x, y }; }); }
@re enum class E { a };
static_assert(enumerators_of(^^E).size() == 2);
struct HasE { @re enum class E { a }; };
static_assert(enumerators_of(^^HasE::E).size() == 2);
template <class T> struct TE { @re enum class E { a }; };
static_assert(enumerators_of(^^TE<int>::E).size() == 2);
consteval decorator_result rc(info) { return replace(^^{ template <class T> concept K = false; }); }
@rc template <class T> concept K = true;
static_assert(!K<int>);
consteval decorator_result rf(info f) {
  return replace(^^{ friend constexpr int get(\(type_of(parameters_of(f)[0]))) { return 1; } });
}
struct HF { @rf friend constexpr int get(HF) { return 0; } };
static_assert(get(HF{}) == 1);
template <class T> struct HT { @rf friend constexpr int get(HT) { return 0; } };
static_assert(get(HT<int>{}) == 1 && get(HT<char>{}) == 1);

// 11.3 at instantiation: a member of an anonymous struct of a class template,
// and a member class only declared in its class, are replaced in each
// specialization.
consteval decorator_result rv7(info c) { return replace(^^{ int \(id(identifier_of(c))) = 7; }); }
consteval decorator_result rz(info c) { return replace(^^{ struct \(id(identifier_of(c))) { int z = 3; }; }); }
template <class T> struct HA { struct { @rv7 int m; }; };
static_assert(HA<int>{}.m == 7);
template <class T> struct HD { @rz struct In; };
static_assert(HD<int>::In{}.z == 3);
// The class of a friend declaration was declared before it: by an earlier
// declaration, or, in a class template, by the template.
struct FX1;
struct HF1 { @rz friend struct FX1; };               // expected-error {{declared before}}
struct HF3 { @rz friend struct FX3; };
static_assert(HF3::FX3{}.z == 3);
// 12.4: a friend that does not depend on the template's parameters is one
// entity: its decorator runs once, where the template is defined.
template <class T> struct HF2 { @rz friend struct FX2; };
HF2<int> hf2; HF2<char> hf2c;
static_assert(HF2<int>::FX2{}.z == 3 && HF2<char>::FX2{}.z == 3);
struct FX4;
template <class T> struct HF4 { @rz friend struct FX4; };   // expected-error {{declared before}}
HF4<int> hf4;   // (with the option the member list is read here)
// The old class leaves lookup: the friend declaration in the tokens
// declares a new one.
consteval decorator_result rfr(info c) { return replace(^^{ friend struct \(id(identifier_of(c))); }); }
struct HF5 { @rfr friend struct FX5; };
struct FX5 { int q = 1; };
static_assert(FX5{}.q == 1);

// 12.4: the block-scope declarations of a function template are decorated
// on each specialization, where they are instantiated, and replaced in
// their place there.
consteval decorator_result rvl(info c) { return replace(^^{ int \(id(identifier_of(c))) = 7; }); }
consteval decorator_result ral(info c) { return replace(^^{ using \(id(identifier_of(c))) = long; }); }
consteval decorator_result rel(info c) { return replace(^^{ enum \(id(identifier_of(c))) { e = 5 }; }); }
constexpr int lv0() { @rvl int m = 1; return m; }
constexpr int la0() { @ral using A = int; return sizeof(A); }
constexpr int le0() { @rel enum E { e }; return e; }
static_assert(lv0() == 7 && la0() == sizeof(long) && le0() == 5);
template <class T> constexpr int lv() { @rvl int m = 1; return m + sizeof(T); }
template <class T> constexpr int la() { int k = 2; @ral using A = T; return sizeof(A) + k; }
template <class T> constexpr int le() { @rel enum E { e }; return e; }
static_assert(lv<char>() == 8 && la<char>() == sizeof(long) + 2 && le<int>() == 5);
// A local class with a default member initializer, replaced by one with
// another (FIX-REPLACE-LOCAL-CLASS-NSDMI: the replacement's initializer is
// the one it was parsed with).
consteval decorator_result rcl(info c) { return replace(^^{ struct \(id(identifier_of(c))) { int v = 7; }; }); }
template <class T> constexpr int lc() { @rcl struct L { int v = 1; }; return L{}.v + sizeof(T); }
static_assert(lc<char>() == 8);
consteval decorator_result boom(info) { throw exception(u8"boom ran", ^^int); }   // expected-error {{boom ran}}
template <class T> int lb() { @boom int m = 1; return m; }
int lbx = lb<int>();

// Spec 11.1: the replaced class is gone; a member of it is not offered as a
// correction for a name the new class does not have.
namespace no_suggestion {
consteval decorator_result rep(info) { return replace(^^{ struct Q1 { }; }); }
@rep struct Q1 { int gone_member; };
int Q1::*p = &Q1::gone_member;   // expected-error-re {{no member named 'gone_member' in 'no_suggestion::Q1'{{$}}}}
}
consteval decorator_result rep_global(info) { return replace(^^{ struct Q2 { }; }); }
@rep_global struct Q2 { int gone_member; };
int Q2::*p2 = &Q2::gone_member;  // expected-error-re {{no member named 'gone_member' in 'Q2'{{$}}}}
