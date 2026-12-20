// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -DCODEGEN -S -emit-llvm -o - %s | FileCheck %s

// recon/spec/behavior.md chapter 15: adding to a complete class; linkage of
// added members.

#include <meta>
using namespace std::meta;

consteval void late(info c) {
  queue_injection(c, ^^{
    static int s2;
    int g() { return 1; }
    friend bool operator==(const \(c)&, const \(c)&) { return true; }
  });
}
consteval decorator_result d(info) { return on_finalize(^^late); }

@d struct F { int x; };              // F gets s2, g and operator==
int F::s2 = 0;
int use_f() { F a{1}, b{2}; return a.g() + (a == b) + F::s2; }

// What is allowed: non-virtual member functions and member templates, static
// members, nested types, aliases, enumerators, friends; a name the class has.
consteval void ok(info c) {
  queue_injection(c, ^^{
    using T = int;
    enum E { e1 };
    struct N { int h() { return 3; } };
    template <class U> int tm(U) { return 2; }
    static int sf() { return 4; }
    int g(int) { return 5; }         // another overload of g(char)
  });
}
consteval decorator_result dok(info) { return on_finalize(^^ok); }
@dok struct A { int g(char) { return 0; } };
int use_a() { A a; return A::N{}.h() + a.tm(1) + A::sf() + a.g(1) + a.g('c') + A::e1 + A::T{}; }

// From on_definition and from the decorators of members.
consteval decorator_result ddef(info) { return on_definition(^^late); }
@ddef struct G { int x; };
int use_g() { return G{}.g(); }
consteval void late_m(info m) { queue_injection(parent_of(m), ^^{ int from_member() { return 6; } }); }
consteval decorator_result dm(info) { return on_finalize(^^late_m); }
struct H { @dm int x; };
int use_h() { return H{}.from_member(); }

#ifndef CODEGEN
consteval decorator_result plain(info) { return keep(); }
@plain struct K { int x; };
consteval { queue_injection(^^K, ^^{ void more(); }); }   // OK: from anywhere (spec 15.1)

consteval void bad(info c) {
  queue_injection(c, ^^{ int y; });
  queue_injection(c, ^^{ virtual void v(); });
  queue_injection(c, ^^{ \(id(identifier_of(c)))(int); });
  queue_injection(c, ^^{ ~\(id(identifier_of(c)))(); });
  queue_injection(c, ^^{ \(id(identifier_of(c)))& operator=(const \(id(identifier_of(c)))&); });
}
consteval decorator_result dbad(info) { return on_finalize(^^bad); }
// The members are where the decorator that runs bad is (each error's
// note shows its line in bad).
@dbad struct B { }; // expected-error {{cannot add a non-static data member to the complete class}} \
                    // expected-error {{cannot add a virtual function to the complete class}} \
                    // expected-error {{cannot add a constructor to the complete class}} \
                    // expected-error {{cannot add a destructor to the complete class}} \
                    // expected-error {{cannot add a copy assignment operator to the complete class}}

struct V { virtual int f() { return 0; } };
consteval void ov(info c) { queue_injection(c, ^^{ int f() { return 1; } }); }
consteval decorator_result dov(info) { return on_finalize(^^ov); }
@dov struct W : V { }; // expected-error {{cannot add a function that overrides a virtual function to the complete class}}
#endif

// 15.2: added members have external linkage and carry a hash of the added
// tokens.
// CHECK-DAG: @_ZN1F2s2B19inj{{[0-9a-f]+}}E =
// CHECK-DAG: define {{.*}} @_ZN1F1gB19inj{{[0-9a-f]+}}Ev(
// CHECK-DAG: define {{.*}} @_ZeqB19inj{{[0-9a-f]+}}RK1FS1_(
// CHECK-DAG: define {{.*}} @_ZN1A1NB19inj{{[0-9a-f]+}}1hEv(
// CHECK-DAG: define {{.*}} @_ZN1A2tmB19inj{{[0-9a-f]+}}IiEEiT_(
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -DCODEGEN -S -emit-llvm -o - %s | FileCheck %s
