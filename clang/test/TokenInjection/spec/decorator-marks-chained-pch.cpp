// What the decorators did to a specialization that an AST file declared, and
// that a chained AST file used first, is kept in the chained file too
// (review O18): its decorators run once (spec 12.4), its friend annotations
// are given once. The specialization tf<int> and the friend function g are
// declared in a.pch (an explicit instantiation declaration, and the friend
// pattern, run no decorators: any reference does), used first in
// b.pch, chained on it, and used again in the translation unit: a second run
// would define ran_for_tf (or annotate g) twice.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -x c++-header a.h -o a.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -x c++-header b.h -include-pch a.pch -o b.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -include-pch b.pch use.cpp

//--- a.h
#include <meta>
using namespace std::meta;
consteval decorator_result d(info) { return define_outside(^^{ int ran_for_tf = 1; }); }
template <class T> @d int tf(T) { return 1; }
extern template int tf<int>(int);
consteval decorator_result tag(info e) { annotate(e, reflect_constant(7)); return keep(); }
template <class T> struct H { @tag friend void g(); };

//--- b.h
inline int use_tf() { return tf(1); }
inline H<int> ha;
void g();

//--- use.cpp
// expected-no-diagnostics
int again() { return tf(1) + ran_for_tf; }
H<char> hb;
static_assert(std::meta::annotations_of(^^g).size() == 1);
