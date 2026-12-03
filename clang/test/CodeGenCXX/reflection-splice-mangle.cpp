// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
//
// Itanium mangling of dependent splices in signatures, as GCC mangles them
// (proposed, itanium-cxx-abi issue 208): <splice> ::= DS <expression>
// [<template-args>] E; obj.[:r:] and p->[:r:] as dt/pt <expression> <splice>;
// decltype of an unparenthesized splice is Dt. The names below are the ones
// GCC (our fork) emits for the same source.

using info = decltype(^^int);
int g;
struct S { int m; };
template <info R> auto f1() -> decltype([:R:]) { return [:R:]; }
template <info R> auto f2(S s) -> decltype(s.[:R:]) { return s.[:R:]; }
template <info R> auto f3(S *p) -> decltype(p->[:R:]) { return p->[:R:]; }
template <class T> T tf(T t) { return t; }
template <info R> auto f4() -> decltype(template [:R:]<int>(0)) { return 0; }

void use() {
  f1<^^g>();
  S s{};
  f2<^^S::m>(s);
  f3<^^S::m>(&s);
  f4<^^tf>();
}

// CHECK-DAG: define {{.*}} @_Z2f1ILDmvr1gEEDtDST_EEv(
// CHECK-DAG: define {{.*}} @_Z2f2ILDmdm1S1mEEDtdtfp_DST_EES0_(
// CHECK-DAG: define {{.*}} @_Z2f3ILDmdm1S1mEEDtptfp_DST_EEPS0_(
// CHECK-DAG: define {{.*}} @_Z2f4ILDmft2tfEEDTclDST_IiEELi0EEEv(

// Dependent type splices: the splice as a type, substitutable.
template <class T> struct C { T t; };
template <info R> void t1(typename [:R:] *) {}
template <info R> void t2(typename [:R:]<int>) {}
template <info R> auto t3(int) -> [:R:] { return {}; }
template <info R> void t4(typename [:R:], typename [:R:]) {}
template <info R, info Q> void t5(typename [:R:], typename [:Q:]) {}

void use2() {
  t1<^^int>(nullptr);
  t2<^^C>({});
  t3<^^int>(0);
  t4<^^int>(0, 0);
  t5<^^int, ^^long>(0, 0);
}

// CHECK-DAG: define {{.*}} @_Z2t1ILDmtyiEEvPDST_E(
// CHECK-DAG: define {{.*}} @_Z2t2ILDmct1CEEvDST_IiEE(
// CHECK-DAG: define {{.*}} @_Z2t3ILDmtyiEEDST_Ei(
// CHECK-DAG: define {{.*}} @_Z2t4ILDmtyiEEvDST_ES0_(
// CHECK-DAG: define {{.*}} @_Z2t5ILDmtyiELDmtylEEvDST_EDST0_E(
