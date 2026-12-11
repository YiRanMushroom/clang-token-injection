// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cc1 -std=c++20 -fexperimental-new-constant-interpreter -emit-module-interface m1.cppm -o m1.pcm
// RUN: %clang_cc1 -std=c++20 -fexperimental-new-constant-interpreter -emit-module-interface m2.cppm -o m2.pcm
// RUN: %clang_cc1 -std=c++20 -fexperimental-new-constant-interpreter -emit-module-interface m3.cppm -o m3.pcm
// RUN: %clang_cc1 -std=c++20 -fexperimental-new-constant-interpreter -fmodule-file=m1=m1.pcm -fmodule-file=m2=m2.pcm -fmodule-file=m3=m3.pcm -verify import-first.cpp
// RUN: %clang_cc1 -std=c++20 -fexperimental-new-constant-interpreter -fmodule-file=m1=m1.pcm -fmodule-file=m2=m2.pcm -fmodule-file=m3=m3.pcm -verify include-first.cpp

// Variables of a header that several modules include in their global module
// fragments, and the translation unit too: the merged declarations share one
// global, whichever declaration created it first. (Before, a global replaced
// through one index stayed in another one, destroyed: an assertion in
// Block::invokeDtor, or a read of an uninitialized global.)

//--- h.h
#ifndef H_H
#define H_H
template <class T> struct traits { static const T max = T(1) << 10; };
template <class T> inline constexpr bool is_ref_v = false;
template <class T> inline constexpr bool is_ref_v<T &> = true;
#endif

//--- m1.cppm
module;
#include "h.h"
export module m1;
export constexpr long f1() { return traits<long>::max + is_ref_v<int &>; }
static_assert(f1() == 1025);

//--- m2.cppm
module;
#include "h.h"
export module m2;
export constexpr long f2() { return traits<long>::max + is_ref_v<int &>; }
static_assert(f2() == 1025);

//--- m3.cppm
module;
#include "h.h"
export module m3;
export constexpr long f3() { return traits<long>::max + is_ref_v<int &>; }
static_assert(f3() == 1025);

//--- import-first.cpp
// expected-no-diagnostics
import m1;
import m2;
import m3;
#include "h.h"
static_assert(traits<long>::max == 1024 && is_ref_v<int &> && !is_ref_v<int>);
static_assert(f1() + f2() + f3() == 3075);

//--- include-first.cpp
// expected-no-diagnostics
#include "h.h"
import m1;
import m2;
import m3;
static_assert(traits<long>::max == 1024 && is_ref_v<int &> && !is_ref_v<int>);
static_assert(f1() + f2() + f3() == 3075);
