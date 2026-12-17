// Spec 3a.8 (MACRO-9): tokens put into a namespace from a class template are
// declarations at that point of the translation unit: a block that runs for
// each specialization and defines the same variable gives a redefinition,
// in both modes; with -fexperimental-macro-support a macro of the member
// list does too (it runs for each specialization).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify=both %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify=both,perm %s
#include <meta>
using seq = std::meta::token_sequence;
template <class T> struct S {
  consteval { std::meta::queue_injection(^^::, ^^{ int zz_dup = 1; }); } // #s
};
// both-error@#s {{redefinition of 'zz_dup'}}
// both-note@#s 0+ {{}}
S<int> s1;
S<char> s2; // both-note 0+ {{}}
consteval seq def_impl(seq, seq) {
  std::meta::queue_injection(^^::, ^^{ int defined_once = 1; }); // #d
  return ^^{ };
}
consteval def!(...) = def_impl;
template <class T> struct M { def!() }; // #m
// perm-error@#m {{redefinition of 'defined_once'}}
// perm-note@#d 0+ {{}}
// perm-note@#m 0+ {{}}
M<int> m1;
M<char> m2; // perm-note 0+ {{}}
