// Spec 2.4: tokens injected at an instantiation see what was visible at the
// template definition. A template read from an AST file (PCH, chained PCH,
// module) sees the same: what its file declared before it and what that file
// imports, not what the file declares after it or what the importer declares.
// pick(long) is visible at the definitions, pick(int) is declared after them,
// and the importer's pick(unsigned) / pick(char) would make pick(1) ambiguous.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include body.h use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -x c++-header body.h -o body.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include-pch body.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -x c++-header -include-pch body.pch chain.h -o chain.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -include-pch chain.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm -DMOD use.cpp

//--- body.h
#include <meta>
constexpr int pick(long) { return 1; }
template <class T> struct V {
  consteval { std::meta::queue_injection(^^{ static constexpr int v = pick(1); }); }
};
template <class T> constexpr int g() {
  consteval { std::meta::queue_injection(^^{ return pick(1); }); }
}
constexpr int pick(int) { return 2; }

//--- chain.h
constexpr int pick(char) { return 4; }

//--- m.cppm
module;
#include "body.h"
export module m;
export using ::V;
export using ::g;
export using ::pick;

//--- use.cpp
// expected-no-diagnostics
#ifdef MOD
import m;
#endif
constexpr int pick(unsigned) { return 3; }
static_assert(V<int>::v == 1);
static_assert(g<int>() == 1);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include body.h use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -x c++-header body.h -o body.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include-pch body.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -x c++-header -include-pch body.pch chain.h -o chain.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -include-pch chain.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm -DMOD use.cpp
