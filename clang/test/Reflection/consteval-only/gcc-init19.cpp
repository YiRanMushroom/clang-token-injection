// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -emit-llvm -o /dev/null \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init19.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.
// expected-no-diagnostics

// PR c++/125280



struct C { decltype(^^::) i; };
struct N { int i; };

template<typename T>
struct X : T { };

auto a = X<C>{};
auto b = X<N>{};
