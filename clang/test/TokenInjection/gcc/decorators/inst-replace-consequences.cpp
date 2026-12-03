// Converted from gcc/testsuite/g++.dg/decorators/inst-replace-consequences.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -fdecorator-eager-instantiation %s -o %t
// RUN: %t
// Replace at instantiation: consequences.  (a) A member function body in
// the replacement is parsed when it is first needed, like those that
// add_members gives at an instantiation; (b) what define_outside of a hook
// declares at an instantiation is declared there, after the definition of
// the template: later code finds it by argument-dependent lookup.

#include <meta>

using namespace std::meta;

consteval decorator_result rep(info spec) {
  return replace(^^{
    struct Box {
      T v;
      int unused () { return this_is_not_declared (v); }
    };
  }).with_next(define_outside(^^{
    int describe (const \(spec)& b) { return sizeof (b.v); }
  }));
}
consteval decorator_result hooked(info) { return on_instantiation(^^rep); }

@hooked template <class T> struct Box { T v; };

template <class T> int via_adl (const Box<T>& b) { return describe (b); }

int main () {
  Box<int> b{};
  if (describe (b) != sizeof (int) || via_adl (Box<short>{}) != sizeof (short))
    __builtin_abort ();
}
