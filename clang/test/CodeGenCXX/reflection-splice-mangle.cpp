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

// Dependent splices in nested-name-specifiers (a namespace or a class once
// substituted): the splice as an unresolved type.
namespace ns { int v; struct In { static int w; }; }
struct S2 { using type = int; static int v;
            template <class T> struct In { using t = T; }; };
template <class T> struct TC { using type = T; static int zero; };
template <info R> typename [:R:]::type n1() { return 0; }
template <info R> auto n2() -> decltype([:R:]::v) { return 0; }
template <info R> void n3(typename [:R:]::template In<int>::t) {}
template <info R> auto n4() -> decltype(template [:R:]<int>::zero) { return 0; }
template <info R> void n5(typename [:R:]<int>::type) {}
template <info R> auto n6() -> decltype([:R:]::In::w) { return 0; }

void use3() {
  n1<^^S2>();
  n2<^^S2>();
  n2<^^ns>();
  n3<^^S2>(0);
  n4<^^TC>();
  n5<^^TC>(0);
  n6<^^ns>();
}

// CHECK-DAG: define {{.*}} @_Z2n1ILDmty2S2EENDST_E4typeEv(
// CHECK-DAG: define {{.*}} @_Z2n2ILDmty2S2EEDtsrDST_E1vEv(
// CHECK-DAG: define {{.*}} @_Z2n2ILDmns2nsEEDtsrDST_E1vEv(
// CHECK-DAG: define {{.*}} @_Z2n3ILDmty2S2EEvNDST_E2InIiE1tE(
// CHECK-DAG: define {{.*}} @_Z2n4ILDmct2TCEEDtsrDST_IiEE4zeroEv(
// CHECK-DAG: define {{.*}} @_Z2n5ILDmct2TCEEvNDST_IiEE4typeE(
// CHECK-DAG: define {{.*}} @_Z2n6ILDmns2nsEEDtsrNDST_E2InE1wEv(
