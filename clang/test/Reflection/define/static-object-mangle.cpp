// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:   --target=x86_64-unknown-linux-gnu -S -emit-llvm -o - %s | FileCheck %s

// A reflection of a template parameter object is a reflection of an object
// (static-object-kind.cpp) and mangles as one: ob <expression>, the
// expression naming the object (L <mangled-name> E), however the reflection
// was made (GCC fork 1bee0a5a67f: Dm ob instead of Dm vr).
//
// The object's own name is Clang's (TA <template-arg>, itanium-cxx-abi #63),
// as for every reference to a template parameter object; the GCC fork writes
// the same L _ZTA... E since 33dd6be13b5 (ABI v22), so the class-object symbol
// below is GCC's. For the arrays made by reflect_constant_string/array GCC
// keeps the const of the element type (A3_Kc LS0_104E), Clang does not.

#include <array>
#include <meta>
#include <string_view>

using namespace std::meta;

template <info R> int f() { return 0; }

struct C { int x; };
template <C c> struct T {};

// CHECK-DAG: define {{.*}} @_Z1fILDmobL_ZTAXtlA3_cLc104ELc105EEEEEEiv(
int s = f<reflect_constant_string(std::string_view("hi"))>();

// define_static_string points into the same object.
static_assert(std::define_static_string("hi") ==
              extract<const char *>(reflect_constant_string("hi")));

// CHECK-DAG: define {{.*}} @_Z1fILDmobL_ZTAXtlA3_iLi1ELi2ELi3EEEEEEiv(
int a = f<reflect_constant_array(std::array{1, 2, 3})>();

// reflect_constant of a class value and a class-type template argument are
// the same object, so the same specialization.
// CHECK-DAG: define {{.*}} @_Z1fILDmobL_ZTAXtl1CLi4EEEEEEiv(
int c = f<reflect_constant(C{4})>();
int d = f<template_arguments_of(^^T<C{4}>)[0]>();
static_assert(reflect_constant(C{4}) == template_arguments_of(^^T<C{4}>)[0]);

// constant_of an array variable is reflect_constant_array of its value; the
// variable itself is a variable.
constexpr int arr[] = {1, 2, 3, 4};
// CHECK-DAG: define {{.*}} @_Z1fILDmobL_ZTAXtlA4_iLi1ELi2ELi3ELi4EEEEEEiv(
int e = f<constant_of(^^arr)>();
// CHECK-DAG: define {{.*}} @_Z1fILDmvrL3arrEEiv(
int g = f<^^arr>();
