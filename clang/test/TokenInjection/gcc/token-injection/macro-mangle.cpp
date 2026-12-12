// Converted from gcc/testsuite/g++.dg/token-injection/macro-mangle.C by dg2lit.py
// clang: the scan-assembler checks are FileCheck lines on the IR.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -S -emit-llvm -o - %s | FileCheck %s
// The mangling of a macro call that waits for the instantiation in a
// signature depends only on the call as written (KNOWN_ISSUES 209):
//   u 12__macro_call X <callee> E [Lj <count> E Ly <hash> E <entity>*]
//     [X <argument> E]* E
// The receiver is the object expression (fp_: the first parameter), the
// unparsed tokens of a raw-token macro are hashed (FNV-1a 64 of their
// spelling with single spaces), the parsed arguments of an expression
// macro are expressions.
#include <meta>
using seq = std::meta::token_sequence;
struct A { int v = 3; int w = 4; };
consteval seq getv(seq r, seq) { return ^^{ (\(r)).v }; } consteval getv!(this auto&&, ...) = getv;
consteval seq pick(seq r, seq a) { return ^^{ (\(r)).\(a) }; } consteval pick!(this auto&&, ...) = pick;
consteval seq pickp(seq r, seq a) { return ^^{ (\(r))->\(a) }; } consteval pickp!(this auto&&, ...) = pickp;
consteval auto inc_impl(seq, seq args) -> seq { return ^^{ (\(args)) + 1 }; }
consteval inc!(int) = inc_impl;
namespace ns {
  consteval inc2!(int) = inc_impl;
}

// Some calls before, so that numbering would differ.
template <class T> auto before(T t) -> decltype(t.getv!(1 2));

template <class T> auto f(T t) -> decltype(t.getv!()) { return t.v; }
template <class T> auto g(T t) -> decltype(t.pick!(v)) { return t.v; }
template <class T> auto h(T t) -> decltype(t.pick!(w)) { return t.w; }
template <class T> auto p(T *t) -> decltype(t->pickp!(w)) { return t->w; }
template <class T> auto k(T t) -> decltype(inc!(t)) { return t + 1; }
template <class T> auto q(T t) -> decltype(ns::inc2!(t)) { return t + 1; }

// A redeclaration has the same call.
template <class T> auto f(T t) -> decltype(t.getv!());

int use ()
{
  A a;
  return f (a) + g (a) + h (a) + p (&a) + k (1) + q (2);
}

// Spec 3.7: a raw-token macro is expanded where the template is defined,
// also with a receiver whose type depends on a template parameter; the
// signature has what it expands to.
// CHECK-DAG: define {{.*}}@_Z1fI1AEDtdtfp_1vET_(
// CHECK-DAG: define {{.*}}@_Z1gI1AEDtdtfp_1vET_(
// CHECK-DAG: define {{.*}}@_Z1hI1AEDtdtfp_1wET_(
// CHECK-DAG: define {{.*}}@_Z1pI1AEDtptfp_1wEPT_(
// A typed macro with an argument that depends on a template parameter is a
// dependent call, mangled as written: the argument is an expression.
// CHECK-DAG: define {{.*}}@_Z1kIiEDTu12__macro_callX3incEXfp_EEET_(
// CHECK-DAG: define {{.*}}@_Z1qIiEDTu12__macro_callXsr2nsE4inc2EXfp_EEET_(
// CHECK-NOT: __macro_call{{[0-9]}}
