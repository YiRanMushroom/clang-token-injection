// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify -Wunused-but-set-variable -Wtautological-pointer-compare -Wduplicate-enum -Wint-in-bool-context %s -fexperimental-new-constant-interpreter
//
// A resolved splice is the expression it designates (SPLICE-WRAP-3): code that
// inspects the form of an expression sees through it. Behaviour as GCC.

using info = decltype(^^int);

namespace bitfield {
// Was an assertion in the bytecode compiler (getBitWidth).
struct S { int bf : 3; int m; };
constexpr int bump() {
  S s{1, 0};
  ++s.[:^^S::bf:];
  s.[:^^S::bf:]++;
  return s.bf;
}
static_assert(bump() == 3);
} // namespace bitfield

namespace union_member {
// Assignment through a splice activates the union member.
union U { int a; int b; };
constexpr int f() {
  U u{.b = 0};
  u.[:^^U::a:] = 10;
  return u.a;
}
static_assert(f() == 10);
} // namespace union_member

namespace virtual_call {
// A splice of a member is not a qualified name: the call is virtual.
struct A { virtual constexpr int g() const { return 1; } };
struct B : A { constexpr int g() const override { return 2; } };
constexpr int h() {
  B b;
  const A &r = b;
  return r.[:^^A::g:]();
}
static_assert(h() == 2);
} // namespace virtual_call

namespace deduction {
template <int N> constexpr int size(const int (&)[N]) { return N; }
constexpr int a3[3] = {};
static_assert(size([:^^a3:]) == 3);
} // namespace deduction

namespace lambda_constant {
// A variable usable in constant expressions needs no capture.
int f() {
  constexpr int k = 3;
  constexpr info r = ^^k;
  auto l = [] { return [:r:]; };
  return l();
}
} // namespace lambda_constant

namespace unused_but_set {
// ^^x reads x, as in GCC.
void reflected() { int x = 0; constexpr info r = ^^x; x = 1; }
void spliced() { int y = 0; [:^^y:] = 1; }
void plain() { int z = 0; z = 1; } // expected-warning {{variable 'z' set but not used}}
} // namespace unused_but_set

namespace null_compare {
bool f() {
  int z;
  return &[:^^z:] != nullptr; // expected-warning {{comparison of address of 'z' not equal to a null pointer is always true}}
}
} // namespace null_compare

namespace field_uninitialized {
// Uses of a field before its initialization are found through splices.
struct R {
  struct Inner { constexpr int f() const { return 0; } };
  int a;
  Inner b;
  R() : a(b.[:^^Inner::f:]()) {} // expected-warning {{field 'b' is uninitialized when used here}}
};
struct P { int num; P() {} P(int *) {} };
struct Q {
  P a;
  Q() : a(&a.[:^^P::num:]) {} // expected-warning {{field 'a' is uninitialized when used here}}
};
// An assignment through a splice initializes the field.
struct V {
  int a, b, c;
  V() : a(this->[:^^V::c:] = 5), b(c), c(a) {}
};
} // namespace field_uninitialized

namespace call_dependent_arguments {
// A call with dependent arguments is checked at instantiation, as for a name.
int gi;
template <class T> void h(T t) { [:^^gi:](t); }
} // namespace call_dependent_arguments

namespace enum_constant_in_bool {
enum E { two = 2 };
bool f(int n) { return n || [:^^two:]; } // expected-warning {{converting the enum constant to a boolean}}
} // namespace enum_constant_in_bool

namespace duplicate_enum {
// 'Max = Count - 1' is the intended duplicate, also through a splice.
enum F { F0, F1, FCount, FMax = [:^^FCount:] - 1 };
} // namespace duplicate_enum

namespace bytecode_direct_load {
// The bytecode compiler loads a variable named directly or through a splice the
// same way (the result for the name is an upstream FIXME: both should be
// accepted, test/AST/ByteCode/literals.cpp switchInSE2).
void f() {
  static_assert(({ // expected-error {{not an integral constant expression}}
    int i = 20; // expected-note {{declared here}} expected-note {{read of non-const variable}}
    [:^^i:];
  }) == 300);
}
} // namespace bytecode_direct_load
