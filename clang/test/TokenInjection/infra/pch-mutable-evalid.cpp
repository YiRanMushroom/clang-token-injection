// An evaluation that starts another one (the initializer of a constexpr
// variable from a precompiled header, evaluated when a function that names it
// is first compiled) gets its own evaluation back afterwards: objects it
// allocates later are its own, and their mutable members can be read. (The
// MSVC debug standard library failed in clangd this way: "read of mutable
// member '_Myfirstiter'".)

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter \
// RUN:   -x c++-header %t/h.h -emit-pch -o %t/h.pch
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter \
// RUN:   -fsyntax-only -include-pch %t/h.pch -verify %t/main.cpp

//--- h.h
#include <meta>

struct Box { mutable int m; };
template <class T> constexpr int width_v = sizeof(T);

consteval int direct() {
  int w = width_v<int>; // evaluated when direct() is first compiled
  Box *b = new Box{w};
  int r = b->m;
  delete b;
  return r;
}

consteval std::meta::token_sequence impl(std::meta::token_sequence,
                                         std::meta::token_sequence) {
  int w = width_v<long long>;
  Box *b = new Box{w};
  int r = b->m;
  delete b;
  return ^^{ constexpr int from_macro = \(std::meta::reflect_constant(r)); };
}
consteval mk!(...) = impl;

//--- main.cpp
// expected-no-diagnostics
static_assert(direct() == sizeof(int));
mk!()
static_assert(from_macro == sizeof(long long));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexperimental-new-constant-interpreter \
// RUN:   -x c++-header %t/h.h -emit-pch -o %t/h.pch
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexperimental-new-constant-interpreter \
// RUN:   -fsyntax-only -include-pch %t/h.pch -verify %t/main.cpp
