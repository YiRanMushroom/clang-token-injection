// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection
// RUN: %{cc} -fsyntax-only -Xclang -verify %t/plain.cpp
// RUN: %{cc} -fexperimental-macro-support -fsyntax-only -Xclang -verify %t/plain.cpp
// RUN: %{cc} --precompile %t/types.cppm -o %t/types.pcm
// RUN: %{cc} -fsyntax-only -Xclang -verify -fmodule-file=types=%t/types.pcm %t/use.cpp
//
// FIX-DISPLAY-INTERP-SUGAR: a type composed over an interpolated type is
// displayed with the qualifiers where they apply: \(t) const * with t = int*
// is int *const *, not "const int **". Each display string tokenizes back
// to the same type; also when the types come from a module.
//--- types.h
#include <meta>
using namespace std::meta;

consteval {
  info p = ^^int *, c = ^^const int, a = ^^int[2], f = ^^void(int),
       fp = ^^void (*)(int), m = ^^int;
  queue_injection(^^{
    using X1 = \(p) const *;
    using X2 = const \(p);
    using X3 = \(p) volatile;
    using X4 = \(p) &;
    using X5 = \(p)[3];
    using X6 = \(p) (*)(int);
    using X7 = \(c) *;
    using X8 = const \(a);
    using X9 = \(f) *;
    using X10 = \(fp) const;
    using X11 = \(fp) *;
    using X12 = volatile \(p) const *;
    using X13 = \(m) const;
    using X14 = \(p) const &&;
  });
}

//--- checks.h
#define SHOWS(N, S)                                                            \
  static_assert(display_string_of(dealias(^^X##N)) == S);                     \
  consteval {                                                                  \
    queue_injection(tokenize("using B" #N " = ",                              \
                             display_string_of(dealias(^^X##N)), ";"));        \
  }                                                                            \
  static_assert(is_same_type(dealias(^^B##N), dealias(^^X##N)));

SHOWS(1, "int *const *")
SHOWS(2, "int *const")
SHOWS(3, "int *volatile")
SHOWS(4, "int *&")
SHOWS(5, "int *[3]")
SHOWS(6, "int *(*)(int)")
SHOWS(7, "const int *")
SHOWS(8, "const int[2]")
SHOWS(9, "void (*)(int)")
SHOWS(10, "void (*const)(int)")
SHOWS(11, "void (**)(int)")
SHOWS(12, "int *const volatile *")
SHOWS(13, "const int")
SHOWS(14, "int *const &&")
//--- plain.cpp
// expected-no-diagnostics
#include "types.h"
#include "checks.h"
//--- types.cppm
module;
#include <meta>
export module types;
export using namespace std::meta;
export {

consteval {
  std::meta::info p = ^^int *, c = ^^const int, a = ^^int[2], f = ^^void(int),
       fp = ^^void (*)(int), m = ^^int;
  queue_injection(^^{
    using X1 = \(p) const *;
    using X2 = const \(p);
    using X3 = \(p) volatile;
    using X4 = \(p) &;
    using X5 = \(p)[3];
    using X6 = \(p) (*)(int);
    using X7 = \(c) *;
    using X8 = const \(a);
    using X9 = \(f) *;
    using X10 = \(fp) const;
    using X11 = \(fp) *;
    using X12 = volatile \(p) const *;
    using X13 = \(m) const;
    using X14 = \(p) const &&;
  });
}

}
//--- use.cpp
// expected-no-diagnostics
#include <meta>
import types;
#include "checks.h"
