// Converted from gcc/testsuite/g++.dg/modules/tokseq-11_a.C, tokseq-11_b.C by dg2lit.py
// XFAIL: *
// clang: needs replace at instantiation across modules (T4-REPLACE, T3-INST, T6-DEC).
// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t
// RUN: split-file --leading-lines %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass --precompile -Xclang -verify %t/tokseq-11_a.cppm -o %t/mt11.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -c %t/mt11.pcm -o %t/mt11.o
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fmodule-file=mt11=%t/mt11.pcm %t/tokseq-11_b.cpp %t/mt11.o -o %t/tokseq-11_b.out
// RUN: %t/tokseq-11_b.out

//--- tokseq-11_a.cppm
// expected-no-diagnostics
//
// Replace at instantiation: a decorated class template in a module
// interface; an importer instantiates it and the on_instantiation hook
// replaces the specialization (or a member of it) there.

module;
#include <meta>
export module mt11;
// dg2lit: was { dg-module-cmi mt11 }
using namespace std::meta;
int internal (int x) { return x * 10; }
export int ex (int x) { return x + 1; }
consteval decorator_result per_arg (info spec) {
  if (template_arguments_of (spec)[0] == ^^int)
    return replace (^^{
      struct Box {
	long wide = ex (1) + internal (2) + \(^^internal) (3);
	int get () const { return (int) wide; }
      };
    });
  return keep ();
}
consteval decorator_result hooked (info) { return on_instantiation (^^per_arg); }
export @hooked template <class T> struct Box { T v; int get () const { return 1; } };

consteval decorator_result widen (info m) {
  if (template_arguments_of (parent_of (m))[0] == ^^int)
    return replace (^^{ long long \(id(identifier_of (m))); });
  return keep ();
}
consteval decorator_result drop (info m) {
  if (template_arguments_of (parent_of (m))[0] == ^^char)
    return discard ();
  return keep ();
}
export template <class T> struct S { @widen T x; @drop int h () const { return 7; } };
// Declared after the template: not seen by the tokens in this unit; in an
// importer the lookup mark does not apply (KNOWN_ISSUES 500, 543).
int late (int) { return 1000; }

//--- tokseq-11_b.cpp
//
//

// The importer includes <meta>: the metafunctions of the module use
// std::meta functions that return std::vector, which the reflection
// library looks up by name (KNOWN_ISSUES 543).
#include <meta>
import mt11;
template <class U> concept has_h = requires (U u) { u.h (); };
int main () {
  // Replaced in the importer; the tokens use an exported name, a name with
  // module linkage and the interpolated reflection of it.
  Box<int> b;
  if (b.get () != 52)
    return 1;
  static_assert (sizeof (Box<int>) == sizeof (long));
  if (Box<short>{}.get () != 1)
    return 2;
  static_assert (__is_same (decltype (S<int>::x), long long));
  static_assert (__is_same (decltype (S<short>::x), short));
  if (S<short>{}.h () != 7)
    return 3;
  static_assert (has_h<S<int>> && !has_h<S<char>>);
  return 0;
}
