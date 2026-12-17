// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec chapters 8 and 9: when decorators run, and their results.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// 8.1 Several decorators.
consteval decorator_result add_x(info c) { return add_members(^^{ int x; }); }
consteval decorator_result count(info c) {
  int n = nonstatic_data_members_of(c, access_context::unchecked()).size();
  return add_members(^^{ static constexpr int n = \(reflect_constant(n)); });
}
@add_x @count struct A { };
static_assert(A::n == 1);
@count @add_x struct B { };
static_assert(B::n == 0);

consteval decorator_result fails(info) { throw 1; }
@fails @add_x struct Fl { };                         // expected-error {{}}
static_assert(nonstatic_data_members_of(^^Fl, access_context::unchecked()).size() == 0);

// The queue: a brings in t (tokens), which runs before b.
consteval int nsm(info c) {
  return static_data_members_of(c, access_context::unchecked()).size();
}
consteval decorator_result qt(seq decl) {
  return add_members(^^{ static constexpr int t_at = 9; });
}
consteval decorator_result qa(info c) {
  return add_members(^^{ static constexpr int a_at = \(reflect_constant(nsm(c))); })
      .with_next(then(^^qt));
}
consteval decorator_result qb(info c) {
  return add_members(^^{ static constexpr int b_at = \(reflect_constant(nsm(c))); });
}
@qa @qb struct Q { };
static_assert(Q::a_at == 0 && Q::b_at == 2);

// 8.2 At which moment.
@count struct P {
  int x, y;
  int get() { return n; }
};
static_assert(P::n == 2);
consteval decorator_result too_early(info c) {
  auto s = size_of(c);                               // expected-error {{}}
  return keep();
}
@too_early struct TE { };

// 8.3 The order for a class: members' decorators, the class's, on_finalize.
consteval decorator_result fin_tag(info c) {
  return define_outside(^^{ constexpr int fin_size = \(reflect_constant(size_of(c))); });
}
consteval decorator_result fin(info c) { return on_finalize(^^fin_tag); }
@fin struct Sized { int a; int b; };
static_assert(fin_size == sizeof(Sized));

// 9 Joining results.
consteval decorator_result joined(info) {
  return add_members(^^{ int v = 7; }).with_next(define_outside(^^{ int helper(); }));
}
@joined struct J { };
static_assert(J{}.v == 7);
int use_helper() { return helper(); }

// 9.1 add_members.
consteval decorator_result am(info) {
  return add_members(^^{ using T = int;  int f() { return 1; }  int data;  virtual void v() { } });
}
@am struct S {
  T early;                                           // expected-error {{unknown type name 'T'}}
  int body() { return f() + T{}; }
};
@am struct AS { private: int hidden; };
int as_f = AS{}.data;
@am class K { public: int shown; };
int k_f = K{}.data;                                  // expected-error {{private member}}
consteval decorator_result am2(info) { return add_members(^^{ public: int p; private: int q; }); }
@am2 class K2 { };
int k2p = K2{}.p;
int k2q = K2{}.q;                                    // expected-error {{private member}}
@am int notclass();                                  // expected-error {{}}
@am struct Fwd;                                      // expected-error {{}}
consteval decorator_result qi(info c) {
  queue_injection(c, ^^{ int from_queue = 3; });
  return keep();
}
@qi struct QI { };
static_assert(QI{}.from_queue == 3);

// 9.2 define_outside.
namespace n {
  consteval decorator_result fac(info c) {
    return define_outside(^^{ \(c) \(id("make_", identifier_of(c)))(); });
  }
  @fac struct W { };
  struct Outer {
    @fac struct In { };
    In in_member;
  };
}
n::W (*mw)() = &n::make_W;
n::Outer::In (*mi)() = &n::make_In;
void f() {
  // L make_L(); in this block, as written there.
  @n::fac struct L { };   // expected-warning {{empty parentheses interpreted as a function declaration}}
  L (*ml)() = &make_L;
}
namespace other { }
consteval decorator_result into(info) { return define_outside(^^{ int g; }, ^^other); }
@into int into_target();
int og = other::g;
consteval decorator_result qo(info) {
  queue_injection(^^{ int qo_out; });
  queue_injection(^^other, ^^{ int qo_other; });
  return keep();
}
@qo int qo_target();
int qo1 = qo_out + other::qo_other;

// 9.3 on_finalize, on_definition.
consteval decorator_result fin_b(info c) {
  return define_outside(^^{ constexpr int b_size = \(reflect_constant(size_of(c))); });
}
consteval decorator_result d(info) { return on_finalize(^^fin_b); }
@d struct FB;
struct FB { int a[4]; };
static_assert(b_size == sizeof(FB));
consteval decorator_result fin_v(info c) {
  return define_outside(^^{ constexpr int v_seen = 1; });
}
consteval decorator_result dv(info) { return on_finalize(^^fin_v); }
@dv int fv = 1;
static_assert(v_seen == 1);
consteval decorator_result fin_m(info f) {
  return define_outside(^^{ constexpr int m_body = \(reflect_constant(body_tokens_of(function_body_of(f)).size())); });
}
consteval decorator_result dm(info) { return on_finalize(^^fin_m); }
struct FM {
  @dm int f() { return 1; }
};
static_assert(m_body == 5);

consteval decorator_result def(info f) {
  return define_outside(^^{ constexpr int h_body = \(reflect_constant(body_tokens_of(function_body_of(f)).size())); });
}
consteval decorator_result od(info) { return on_definition(^^def); }
@od int h();
int h() { return 1; }
static_assert(h_body == 5);

// 9.4 on_class_completing, on_derived.
consteval decorator_result check(info cls) {
  return add_members(^^{ int \(id("chk", nonstatic_data_members_of(cls, access_context::unchecked()).size())); });
}
consteval decorator_result m(info) { return on_class_completing(^^check); }
struct CS {
  @m int a;
  @m int b;
};
static_assert(sizeof(CS) == 4 * sizeof(int));
int cs = CS{}.chk2 + CS{}.chk3;

consteval decorator_result reg(info derived) {
  return add_members(^^{ static constexpr bool registered = true; });
}
consteval decorator_result root(info) { return on_derived(^^reg); }
@root struct Base { };
struct D1 : Base { };
struct D2 : D1 { };
struct M2 : D1, Base { };                            // expected-warning {{inaccessible}}
template <class T> struct DT : D1 { };
static_assert(D1::registered && D2::registered && M2::registered && DT<int>::registered);
template <class C> constexpr bool has_reg = requires { C::registered; };
static_assert(!has_reg<Base>);

consteval decorator_result again(info c) { return on_class_completing(^^again); }
consteval decorator_result loop(info) { return on_class_completing(^^again); }
struct Loop { @loop int a; };                        // expected-error {{256}}

// Spec 9.2: what a decorator queues while it runs comes first, in call
// order, then what it returns, in the order written.
consteval decorator_result queued_then_returned(info c) {
  queue_injection(^^{ constexpr int qr1 = 1; });
  queue_injection(^^{ constexpr int qr2 = qr1 + 1; });
  return define_outside(^^{ constexpr int qr3 = qr2 + 1; })
      .with_next(define_outside(^^{ constexpr int qr4 = qr3 + 1; }));
}
@queued_then_returned struct QR { };
static_assert(qr4 == 4);
consteval decorator_result members_queued_then_returned(info c) {
  queue_injection(c, ^^{ static constexpr int m1 = 1; });
  return add_members(^^{ static constexpr int m2 = m1 + 1; });
}
@members_queued_then_returned struct MQR { };
static_assert(MQR::m2 == 2);
void queued_then_returned_local() {
  @queued_then_returned struct L { };
  static_assert(qr4 == 4);
}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
