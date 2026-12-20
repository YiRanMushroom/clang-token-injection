// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fmodule-file=m=m.pcm -fsyntax-only -Xclang -verify impl.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fmodule-file=m=m.pcm -fsyntax-only -Xclang -verify use.cpp
//
// The parameters a token decorator rewrites, as written, and the body of a
// class template member defined outside the class, through a module: the
// definition in an implementation unit writes the declaration's tokens, and
// an importer calls the rewritten functions.

//--- m.cppm
module;
#include <meta>
export module m;
export consteval std::meta::decorator_result with_n(std::meta::token_sequence p) {
  return std::meta::replace(^^{ \(p), int n });
}
export struct C {
  int f(@with_n int v);
  int g(@with_n int v);
};
export template <class T> struct S {
  constexpr int f(@with_n T v);
};
template <class T> constexpr int S<T>::f(@with_n T v) { return n; }

//--- impl.cpp
module m;
int C::f(@with_n int v) { return v + n; }
int C::g(int v, int n) { return n; } // expected-error {{the definition of 'g' outside its class does not write the rewritten parameters with the tokens of its declaration}}
// expected-note@m.cppm:9 {{the declaration rewrites these parameters}}

//--- use.cpp
// expected-no-diagnostics
#include <type_traits>
import m;
static_assert(std::is_same_v<decltype(&C::f), int (C::*)(int, int)>);
int call() { return C().f(1, 2); }
static_assert(S<int>().f(1, 3) == 3);
