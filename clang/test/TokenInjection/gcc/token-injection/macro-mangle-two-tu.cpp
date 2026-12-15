// Converted from gcc/testsuite/g++.dg/token-injection/macro-mangle-two-tu.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro -I %S/Inputs %s %S/Inputs/macro-mangle-two-tu-aux.cc -o %t
// RUN: %t
// A macro call in a signature is expanded where the template is defined
// (restrictive 3a.5, P3294 bb3efe0), so its mangling does not depend on its
// number in the translation unit: this translation unit has more such calls
// before the shared declarations than macro-mangle-two-tu-aux.cc, which
// defines the specializations called here.
#include <meta>
using seq = std::meta::token_sequence;
consteval seq other(seq r, seq) { return ^^{ (\(r)).v }; } consteval other!(this ..., ...) = other;
template <class T> auto shift1(T t) -> decltype(t.other!());
template <class T> auto shift2(T t) -> decltype(t.other!(1 2 3));
#include "macro-mangle-two-tu.h"

int main ()
{
  A a;
  if (f (a) != 3 || g (a) != 4)
    __builtin_abort ();
}
