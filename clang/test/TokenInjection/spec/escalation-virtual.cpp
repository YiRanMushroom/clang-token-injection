// Spec 6a (P3294 e5552bd, in every mode): a virtual function does not
// escalate (a consteval function may not override, or be overridden by, one
// that is not), so a consteval call in its body that is not a constant
// expression is the usual error (FIX-VIRTUAL-ESCALATION; before, the
// override escalated and code generation asserted).
// RUN: %clang_cc1 -std=c++20 -triple x86_64-linux-gnu -emit-llvm-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -triple x86_64-linux-gnu -emit-llvm-only -verify %s
consteval int id(int x) { return x; }
struct B { virtual constexpr int f(int x) const { return x; } };
struct D : B { constexpr int f(int x) const override { return id(x); } }; // expected-error {{call to consteval function 'id' is not a constant expression}} expected-note {{function parameter 'x' with unknown value cannot be used in a constant expression}} expected-note {{declared here}}
D d;
// A virtual function's constant consteval call is fine; a non-virtual one
// still escalates.
struct E : B { constexpr int f(int) const override { return id(3); } };
E e;
struct N { constexpr int g(int x) const { return id(x); } };
static_assert(N{}.g(4) == 4);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++20 -triple x86_64-linux-gnu -emit-llvm-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -emit-llvm-only -verify %s
