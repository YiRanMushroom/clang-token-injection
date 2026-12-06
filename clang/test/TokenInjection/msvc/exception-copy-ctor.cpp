// The copy constructor of an exception object (Microsoft C++ ABI) is kept in
// module files and precompiled headers: code generated from them names it in
// the catchable type, so that std::current_exception() copies the object.
//
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fcxx-exceptions -fexceptions \
// RUN:   -emit-module-interface %t/m.cppm -o %t/m.pcm
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fcxx-exceptions -fexceptions \
// RUN:   -emit-llvm %t/m.pcm -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fcxx-exceptions -fexceptions \
// RUN:   -x c++-header -emit-pch %t/h.h -o %t/h.pch
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++20 -fcxx-exceptions -fexceptions \
// RUN:   -include-pch %t/h.pch -emit-llvm %t/use.cpp -o - | FileCheck %s

// CHECK: @"_CT??_R0?AUE@@@8??0E@@QEAA@AEBU0@@Z{{[0-9]+}}"

//--- m.cppm
export module m;
export struct E { E(); E(const E &); ~E(); };
export void f() { throw E(); }

//--- h.h
struct E { E(); E(const E &); ~E(); };
inline void f() { throw E(); }

//--- use.cpp
void g() { f(); }
