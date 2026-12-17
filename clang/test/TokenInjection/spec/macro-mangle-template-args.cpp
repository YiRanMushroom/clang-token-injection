// A macro call in a function signature is expanded where the template is
// defined and mangled as what it expands to, template arguments of
// m<args>!(...) included; the same through a precompiled header. (A macro
// template with dependent template arguments is ill-formed by default since
// P3294 bb3efe0: spec/restrictive-operators-only-wait.cpp.)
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
template <class T> auto f3(T t) -> decltype(tpick<long>!(t)) { return t; }
#else
int a = f1(1);
int c = f3(1);
#endif

// CHECK-DAG: define {{.*}}@_Z2f1IiEDTplfp_Li1EET_(
// CHECK-DAG: define {{.*}}@_Z2f3IiEDTplfp_Lm8EET_(
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -include %s -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-linux-gnu -include-pch %t.pch -emit-llvm -o - %s | FileCheck %s
