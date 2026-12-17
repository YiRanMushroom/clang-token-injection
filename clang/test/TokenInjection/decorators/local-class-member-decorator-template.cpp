// Spec 9.2, 12.4 (DECO-1): a decorated member of a local class in a function
// template runs its decorators at the class's instantiation; what
// define_outside gives goes into the block, after the class (the class's
// statement is kept for its specializations as a decorated declaration is).
// The instantiation asserted. Both modes.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -c -o /dev/null -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -c -o /dev/null -Xclang -verify %s
// expected-no-diagnostics
#include <meta>
using namespace std::meta;
consteval decorator_result fac(info c) {
  return define_outside(^^{ constexpr int \(id("after_", identifier_of(c))) = 1; });
}
template <class T> int h() {
  struct Loc { @fac T tv; };
  return sizeof(Loc);
}
int hh = h<int>();
// Nested: a member of a class nested in the local class.
template <class T> int h2() {
  struct Out { struct In { @fac T tv2; }; };
  return sizeof(typename Out::In);
}
int hh2 = h2<long>();
consteval decorator_result qi(info m) { queue_injection(parent_of(m), ^^{ int extra; }); return keep(); }
template <class T> constexpr int k() { struct Loc { @qi T tv; }; return sizeof(Loc); }
static_assert(k<int>() == 2 * sizeof(int));
