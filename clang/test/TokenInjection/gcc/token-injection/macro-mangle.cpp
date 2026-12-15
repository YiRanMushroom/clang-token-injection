// Converted from gcc/testsuite/g++.dg/token-injection/macro-mangle.C by dg2lit.py
// clang: the scan-assembler checks are FileCheck lines on the IR.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -S -emit-llvm -o - %s | FileCheck %s
// A macro call in a signature is expanded where the template is defined
// (restrictive 3a.5, P3294 bb3efe0: only an operator expression waits; a
// typed call with a dependent argument is ill-formed, see
// spec/restrictive-operators-only-wait.cpp): the signature has what it
// expands to, and no call is mangled as written.
#include <meta>
using seq = std::meta::token_sequence;
struct A { int v = 3; int w = 4; };
consteval seq getv(seq r, seq) { return ^^{ (\(r)).v }; } consteval getv!(this ..., ...) = getv;
consteval seq pick(seq r, seq a) { return ^^{ (\(r)).\(a) }; } consteval pick!(this ..., ...) = pick;
consteval seq pickp(seq r, seq a) { return ^^{ (\(r))->\(a) }; } consteval pickp!(this ..., ...) = pickp;

// Some calls before, so that numbering would differ.
template <class T> auto before(T t) -> decltype(t.getv!(1 2));

template <class T> auto f(T t) -> decltype(t.getv!()) { return t.v; }
template <class T> auto g(T t) -> decltype(t.pick!(v)) { return t.v; }
template <class T> auto h(T t) -> decltype(t.pick!(w)) { return t.w; }
template <class T> auto p(T *t) -> decltype(t->pickp!(w)) { return t->w; }

// A redeclaration has the same call.
template <class T> auto f(T t) -> decltype(t.getv!());

int use ()
{
  A a;
  return f (a) + g (a) + h (a) + p (&a);
}

// Spec 3.7: a raw-token macro is expanded where the template is defined,
// also with a receiver whose type depends on a template parameter; the
// signature has what it expands to.
// CHECK-DAG: define {{.*}}@_Z1fI1AEDtdtfp_1vET_(
// CHECK-DAG: define {{.*}}@_Z1gI1AEDtdtfp_1vET_(
// CHECK-DAG: define {{.*}}@_Z1hI1AEDtdtfp_1wET_(
// CHECK-DAG: define {{.*}}@_Z1pI1AEDtptfp_1wEPT_(
// CHECK-NOT: __macro_call{{[0-9]}}
