// Spec 14 (SPEC-AT-RUNTIME-TEMPLATE-ONCE): entries queued in a template
// specialization run once in the program for each specialization, whichever
// translation units form it: by a decorator of a class template, a block of
// a class template and a block of a function template, from a header and
// from a module. Other entries run once per translation unit.
// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile m.cppm -o m.pcm
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators -fmodule-file=m=m.pcm m.pcm a.cpp b.cpp main.cpp -o prog
// RUN: ./prog | FileCheck %s
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support --precompile m.cppm -o mp.pcm
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fmodule-file=m=mp.pcm mp.pcm a.cpp b.cpp main.cpp -o progp
// RUN: ./progp | FileCheck %s
// CHECK: box 2 block 2 fn 1 mbox 1 tu 3

//--- reg.h
#include <meta>
inline int box = 0, block = 0, fn = 0, tu = 0;
consteval std::meta::decorator_result reg(std::meta::info) {
  std::meta::at_runtime(^^{ ++box; });
  return std::meta::keep();
}
template <class T> @reg struct Box { };
template <class T> struct Blk { consteval { std::meta::at_runtime(^^{ ++block; }); } };
template <class T> void g() { consteval { std::meta::at_runtime(^^{ ++fn; }); } }
consteval { std::meta::at_runtime(^^{ ++tu; }); }

//--- m.cppm
module;
#include <meta>
export module m;
export inline int mbox = 0;
consteval std::meta::decorator_result mreg(std::meta::info) {
  std::meta::at_runtime(^^{ ++mbox; });
  return std::meta::keep();
}
export template <class T> @mreg struct MBox { };

//--- a.cpp
#include "reg.h"
import m;
Box<short> a1; Box<int> a2; Blk<short> a3; MBox<short> a4;
void fa() { g<char>(); }

//--- b.cpp
#include "reg.h"
import m;
Box<short> b1; Blk<short> b2; Blk<long> b3; MBox<short> b4;
void fb() { g<char>(); }

//--- main.cpp
#include "reg.h"
#include <cstdio>
import m;
int main() {
  std::printf("box %d block %d fn %d mbox %d tu %d\n", box, block, fn, mbox, tu);
}
