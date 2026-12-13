// Spec 3.7: a dependent call in a function signature is part of the mangled
// name as written, template arguments of m<args>!(...) included; the same
// through a precompiled header.
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -triple x86_64-linux-gnu -include %s -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -triple x86_64-linux-gnu -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -triple x86_64-linux-gnu -include-pch %t.pch -emit-llvm -o - %s | FileCheck %s

#ifndef HEADER_INCLUDED
#define HEADER_INCLUDED
using seq = std::meta::token_sequence;
consteval seq pick_impl(seq, seq a) { return ^^{ (\(a)) + 1 }; }
consteval pick!(...) = pick_impl;
template <class U> consteval seq tpick_impl(seq, seq a) { return ^^{ (\(a)) + sizeof(\(^^U)) }; }
template <class U> consteval tpick!(...) = tpick_impl<U>;
template <class T> auto f1(T t) -> decltype(pick!(t)) { return t; }
template <class T> auto f2(T t) -> decltype(tpick<T>!(t)) { return t; }
template <class T> auto f3(T t) -> decltype(tpick<long>!(t)) { return t; }
template <class U> consteval seq tsize_impl(seq, seq) { return ^^{ sizeof(\(^^U)) }; }
template <class U> consteval tsize!(...) = tsize_impl<U>;
template <class T> auto f4(T) -> decltype(tsize<T>!()) { return sizeof(T); }
#else
int a = f1(1);
int b = f2(1);
int c = f3(1);
int d = f4(1);
#endif

// A call that is expanded where the template is defined (raw tokens, known
// template arguments) is mangled as what it expands to.
// CHECK-DAG: define {{.*}}@_Z2f1IiEDTplfp_Li1EET_(
// CHECK-DAG: define {{.*}}@_Z2f2IiEDTu12__macro_callX5tpickIT_EELj1ELy12638201494206808739EEES0_(
// CHECK-DAG: define {{.*}}@_Z2f3IiEDTplfp_Lm8EET_(
// CHECK-DAG: define {{.*}}@_Z2f4IiEDTu12__macro_callX5tsizeIT_EELj0ELy14695981039346656037EEES0_(
