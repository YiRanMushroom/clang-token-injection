// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s \
// RUN:   -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++26 -freflection -triple x86_64-unknown-linux-gnu \
// RUN:   -fexperimental-new-constant-interpreter -emit-llvm -o - %s | FileCheck %s

// '^^nested-name-specifier template identifier' without template arguments
// reflects the template, also when the scope is dependent.

// expected-no-diagnostics

using info = decltype(^^int);

struct A {
  template <class> struct Inner {};
  template <class> static void f();
  template <class> static constexpr int v = 0;
  template <class> using Alias = int;
};
namespace ns {
template <class> void g();
template <class> int vt;
template <class> struct CT {};
template <class> concept Co = true;
}

static_assert(^^ns::template g == ^^ns::g);
static_assert(^^ns::template CT == ^^ns::CT);
static_assert(^^ns::template vt == ^^ns::vt);
static_assert(^^ns::template Co == ^^ns::Co);
static_assert(^^A::template Inner == ^^A::Inner);
static_assert(^^A::template f == ^^A::f);

template <class T> consteval info inner() { return ^^T::template Inner; }
template <class T> consteval info function() { return ^^T::template f; }
template <class T> consteval info variable() { return ^^T::template v; }
template <class T> consteval info alias() { return ^^T::template Alias; }
static_assert(inner<A>() == ^^A::Inner);
static_assert(function<A>() == ^^A::f);
static_assert(variable<A>() == ^^A::v);
static_assert(alias<A>() == ^^A::Alias);
static_assert(inner<A>() != function<A>());

// In a signature: redeclarations match, and the specialization's argument
// is the member template.
template <info R> struct S {};
template <class T> S<^^T::template Inner> sig();
template <class T> S<^^T::template Inner> sig() { return {}; }
static_assert(__is_same(decltype(sig<A>()), S<^^A::Inner>));

// CHECK: define {{.*}} @_Z3sigI1AE1SILDmdesrT_5InnerEEv(
void use() { sig<A>(); }
