// recon/spec/behavior.md 2.7, example 3: is_well_formed: the tokens around the part choose the kind of construct.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

extern void (*glad_glClear)(unsigned);                   // a variable read at run time
consteval bool is_constant(std::meta::token_sequence value) {
  return is_well_formed(^^{ constexpr auto probe_ = ( \(value) ); });
}
consteval {
  bool x = is_constant(^^{ 0x0004 });                     // true
  bool y = is_constant(^^{ });                            // false: `( )` is no expression
  bool z = is_constant(^^{ glad_glClear });               // false: a variable read at run time
  if (!x) throw 'x';
  if (y) throw 'y';
  if (z) throw 'z';
}
