// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec rulings of 7695e38: 13.3, 8.4, 9.2, 10.4.
#include <meta>
using namespace std::meta;

// 13.3: @m with no brackets is m!().
@std::meta::macro consteval token_sequence tag(token_sequence, token_sequence args) {
  return ^^{ static constexpr int tagged = 7 \(args); };   // args is empty
}
struct M1 { @tag int x; };
static_assert(M1::tagged == 7);

// 8.4: a member decorator adds to its class with queue_injection(parent_of(m), tokens).
consteval decorator_result acc(info m) {
  queue_injection(parent_of(m), ^^{ constexpr int get() const { return \(id(identifier_of(m))); } });
  return keep();
}
struct G { @acc int v = 4; };
static_assert(G{}.get() == 4);

// 9.2: in define_outside tokens, the class of an out-of-class definition by its reflection.
consteval decorator_result outf(info c) { return define_outside(^^{ int \(c)::f() { return 5; } }); }
@outf struct D { int f(); };
namespace N { @outf struct E { int f(); }; struct O { @outf struct I { int f(); }; }; }
int useD() { return D{}.f() + N::E{}.f() + N::O::I{}.f(); }

// 10.4: a parameter by its reflection in set_body, also an unnamed one.
consteval decorator_result fwd(info f) {
  info p = parameters_of(f)[0];
  set_body(f, ^^{ { return \(p) + 1; } });
  return keep();
}
@fwd constexpr int inc(int);
static_assert(inc(2) == 3);
@fwd constexpr int inc2(int named);
static_assert(inc2(4) == 5);
struct S { @fwd constexpr int m(int) const; };
static_assert(S{}.m(1) == 2);
consteval decorator_result fwd2(info f) {
  info a = parameters_of(f)[0], b = parameters_of(f)[1];
  set_body(f, ^^{ { return \(a) * \(b); } });
  return keep();
}
@fwd2 constexpr long mul(long, long);
static_assert(mul(3, 4) == 12);
consteval decorator_result viaLambda(info f) {
  info p = parameters_of(f)[0];
  set_body(f, ^^{ { return [&] { return \(p) * 10; }(); } });
  return keep();
}
@viaLambda constexpr int ten(int);
static_assert(ten(3) == 30);
// Outside a body of its function a parameter is not a variable.
int bad = [: parameters_of(^^inc)[0] :];   // expected-error {{cannot splice a parameter reflection as an expression}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
