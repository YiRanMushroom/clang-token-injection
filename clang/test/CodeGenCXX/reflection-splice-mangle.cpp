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
