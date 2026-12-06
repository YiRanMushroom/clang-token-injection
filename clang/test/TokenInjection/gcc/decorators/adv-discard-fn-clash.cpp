// Converted from gcc/testsuite/g++.dg/decorators/adv-discard-fn-clash.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Adversarial round 1, rule 1 (bugs 1 and 2; reproducers 10, 10b): a
// discarded function keeps existing with internal linkage and a symbol name
// of its own; a later function of the same name (here even with the same
// mangled name, the return type is not mangled) is another function, and
// the code generated for the old one keeps calling the old one.

#include <meta>
using namespace std::meta;

consteval decorator_result dis(info) { return discard(); }
consteval decorator_result caller(info f) {
  return define_outside(^^{ int \(id("call_", identifier_of(f)))() { return \(id(identifier_of(f)))(); } });
}

// inline: once two definitions in one comdat group (ICE).
@dis @caller inline int ih() { return 1; }
inline long ih() { return 2; }

// not inline: once two definitions of _Z1hv in the assembler output.
@dis @caller int h() { return 10; }
long h() { return 20; }

// a function template.
consteval decorator_result tcaller(info f) {
  return define_outside(^^{ int call_tp() { return tp(1); } });
}
@dis @tcaller template <class T> int tp(T) { return 100; }
template <class T> long tp(T) { return 200; }

int main() {
  if (call_ih() != 1 || ih() != 2)
    __builtin_abort ();
  if (call_h() != 10 || h() != 20)
    __builtin_abort ();
  if (call_tp() != 100 || tp(1) != 200)
    __builtin_abort ();
}
