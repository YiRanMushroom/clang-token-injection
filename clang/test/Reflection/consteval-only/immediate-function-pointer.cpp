// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s \
// RUN:   -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++26 -freflection -DCODEGEN -emit-llvm -o - %s \
// RUN:   -fexperimental-new-constant-interpreter | FileCheck %s

// P4101R1 (user decision 2026-12-04): a constexpr variable may point to an
// immediate function; it is then an immediate variable (its value is
// consteval-only). Using it outside an immediate function context is
// ill-formed, and it never reaches code generation. GCC still rejects the
// declarations (g++.dg/reflect/value2.C, dg-bogus xfail).

consteval int plus1(int x) { return x + 1; }
struct O { consteval int f() const { return 1; } };
struct H { int (*fp)(int); };

constexpr auto b = plus1;
constexpr auto pm = &O::f;
constexpr H h{plus1};
static_assert(b(1) == 2 && h.fp(2) == 3 && (O{}.*pm)() == 1);

consteval int use() { return b(3) + h.fp(1); }
int ok = use();

// A lambda escalates: it becomes immediate.
constexpr int viaLambda = [] { return b(5); }();

#ifndef CODEGEN
consteval auto get() { return plus1; }
int r1() { return b(1); } // expected-error {{consteval-only value outside an immediate function context}}
                          // expected-note@16 {{'b' is an immediate variable}}
int (*r2)(int) = b; // expected-error {{'r2' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{a pointer to the immediate function 'plus1' is a consteval-only value}}
auto r3 = h; // expected-error {{'r3' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{a pointer to the immediate function 'plus1' is a consteval-only value (subobject fp)}}
int (*r4)(int) = get(); // expected-error {{'r4' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{a pointer to the immediate function 'plus1' is a consteval-only value}}
void r5() { auto p = pm; (void)p; } // expected-error {{'p' is initialized with a consteval-only value but is not declared constexpr}}
                                    // expected-note@17 {{'pm' is an immediate variable}}
// A constexpr function that is not a template is not immediate-escalating.
constexpr int r6(int i) { return b(i); } // expected-error {{consteval-only value outside an immediate function context}}
                                         // expected-note@16 {{'b' is an immediate variable}}
#endif

// CHECK-NOT: @b =
// CHECK-NOT: @pm =
// CHECK-NOT: @h =
// CHECK-NOT: plus1
// CHECK: @ok = global i32 6
// CHECK-NOT: plus1
