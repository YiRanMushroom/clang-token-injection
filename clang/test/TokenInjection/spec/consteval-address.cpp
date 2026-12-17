// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -triple x86_64-linux-gnu -emit-llvm -o - %s -DNO_ERRORS | FileCheck %s

// Spec chapter 6: the address of a consteval function in a constexpr variable.

consteval int plus1(int x) { return x + 1; }
struct O { consteval int f() const { return 7; } };

constexpr auto b  = plus1;           // a pointer to plus1
constexpr auto pm = &O::f;           // a pointer to member function

// Calling through it is the same as calling the function.
static_assert(b(1) == 2);
static_assert((O{}.*pm)() == 7);
int m = b(1);                        // 2, exactly as `int m = plus1(1);`

// It may be a template argument: that is a constant-evaluated context.
template <auto F>
int call() { return F(1); }
int v = call<b>();                   // 2; F(1) is plus1(1)

template <int (*F)(int)>
int call2() { return (F)(2); }
int v2 = call2<b>();                 // 3

template <auto M>
int callm() { return (O{}.*M)(); }
int v3 = callm<pm>();                // 7

// CHECK: @m = {{.*}}global i32 2,
// CHECK-LABEL: define {{.*}} @_Z4callITnDaXadL_Z5plus1iEEEiv()
// CHECK: ret i32 2
// CHECK-LABEL: define {{.*}} @_Z5call2IXadL_Z5plus1iEEEiv()
// CHECK: ret i32 3

#ifndef NO_ERRORS
auto bad = plus1;                    // expected-error {{'bad' is initialized with a consteval-only value but is not declared constexpr}}
int k(int i) { return b(i); }        // expected-error {{call to consteval function 'plus1' is not a constant expression}} \
                                     // expected-note {{function parameter 'i' with unknown value cannot be used in a constant expression}} \
                                     // expected-note {{declared here}}

// It cannot reach run time in any way.
auto r = b;                          // expected-error {{'r' is initialized with a consteval-only value but is not declared constexpr}}
void take(int (*)(int));
void g() {
  take(b);                           // expected-error {{consteval-only value outside an immediate function context}}
  auto p = &b;                       // expected-error {{'p' is initialized with a consteval-only value but is not declared constexpr}}
}
#endif
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -verify -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -emit-llvm -o - %s -DNO_ERRORS | FileCheck %s
