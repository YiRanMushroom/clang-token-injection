// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s \
// RUN:   -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++26 -freflection -DCODEGEN -emit-llvm -o - %s \
// RUN:   -fexperimental-new-constant-interpreter | FileCheck %s

// P4101R1 (user decision 2026-12-04): a constexpr variable may point to an
// immediate function; it is then an immediate variable (its value is
// consteval-only). Using it outside an immediate function context is
// ill-formed, and it never reaches code generation, except that a call
// through it is an immediate invocation, like a direct call, and a constant
// read of a subobject that is not consteval-only is a constant (GCC
// 9b278db6e55, g++.dg/reflect/consteval-only-fnptr1.C).

consteval int plus1(int x) { return x + 1; }
struct O { consteval int f() const { return 1; } };
struct H { int (*fp)(int); };
struct HN { int (*fp)(int); int n; };

constexpr auto b = plus1;
constexpr auto pm = &O::f; // #pm
constexpr H h{plus1};
constexpr HN hn{plus1, 7}; // #hn
static_assert(b(1) == 2 && h.fp(2) == 3 && (O{}.*pm)() == 1);

consteval int use() { return b(3) + h.fp(1); }
int ok = use();

// A lambda escalates: it becomes immediate.
constexpr int viaLambda = [] { return b(5); }();

// Constant calls through b, h.fp and pm, and a constant read of hn.n.
int m = b(1);
int r1() { return b(1) + h.fp(2) + (O{}.*pm)(); }
int r7() { return hn.n; }
// A template argument with the value of b is the same as plus1 (C++26: an
// immediate template parameter object).
template <auto F> constexpr int call() { return F(10); }
template <auto F> struct C { static constexpr auto f = F; };
int r8() { return call<b>() + C<b>::f(20); }

#ifndef CODEGEN
consteval auto get() { return plus1; }
int (*r2)(int) = b; // expected-error {{'r2' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{a pointer to the immediate function 'plus1' is a consteval-only value}}
auto r3 = h; // expected-error {{'r3' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{a pointer to the immediate function 'plus1' is a consteval-only value (subobject fp)}}
int (*r4)(int) = get(); // expected-error {{'r4' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{a pointer to the immediate function 'plus1' is a consteval-only value}}
void r5() { auto p = pm; (void)p; } // expected-error {{'p' is initialized with a consteval-only value but is not declared constexpr}}
                                    // expected-note@#pm {{'pm' is an immediate variable}}
// A constexpr function that is not a template is not immediate-escalating:
// a call through b that is not a constant expression is ill-formed.
constexpr int r6(int i) { return b(i); } // expected-error {{call to consteval function 'plus1' is not a constant expression}}
                                         // expected-note@-1 {{function parameter 'i' with unknown value cannot be used in a constant expression}} expected-note@-1 {{declared here}}
int r9() { return hn.fp != nullptr; } // expected-error {{consteval-only value outside an immediate function context}}
                                      // expected-note@#hn {{'hn' is an immediate variable}}
#endif

// CHECK-NOT: @b =
// CHECK-NOT: @pm =
// CHECK-NOT: @h =
// CHECK-NOT: @_Z5plus1i
// CHECK: @ok = global i32 6
// CHECK: @m = global i32 2
// CHECK-NOT: @_Z5plus1i
// CHECK-LABEL: define {{.*}} @_Z2r1v(
// CHECK: ret i32 6
// CHECK-LABEL: define {{.*}} @_Z2r7v(
// CHECK: ret i32 7
// F(10) in call<b> is an immediate invocation of plus1 (behavior.md 6), so
// call<b> is an ordinary function returning 11; nothing calls plus1.
// CHECK-LABEL: define {{.*}} @_Z2r8v(
// CHECK: call noundef i32 @_Z4callITnDaXadL_Z5plus1iEEEiv()
// CHECK-LABEL: define {{.*}} @_Z4callITnDaXadL_Z5plus1iEEEiv()
// CHECK-NEXT: entry:
// CHECK-NEXT: ret i32 11
// CHECK-NOT: @_Z5plus1i
