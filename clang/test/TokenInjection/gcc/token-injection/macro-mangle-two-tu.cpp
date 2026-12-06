// Converted from gcc/testsuite/g++.dg/token-injection/macro-mangle-two-tu.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro -I %S/Inputs %s %S/Inputs/macro-mangle-two-tu-aux.cc -o %t
// RUN: %t
// A macro call that waits for the instantiation in a signature is mangled
// by what is written, not by its number in the translation unit
// (KNOWN_ISSUES 209): this translation unit has more such calls before the
// shared declarations than macro-mangle-two-tu-aux.cc, which defines the
// specializations called here.
#include <meta>
using seq = std::meta::token_sequence;
consteval seq other(seq r, seq) { return ^^{ (\(r)).v }; } consteval other!(this auto&&, ...) = other;
template <class T> auto shift1(T t) -> decltype(t.other!());
template <class T> auto shift2(T t) -> decltype(t.other!(1 2 3));
#include "macro-mangle-two-tu.h"

int main ()
{
  A a;
  if (f (a) != 3 || g (a) != 4 || k (5) != 6)
    __builtin_abort ();
}
