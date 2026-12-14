// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
// XFAIL: *
// GAP-ADD-BASE-DEPENDENCE: archive behavior-restrictive.md 3a.1 by default: a base that add_base adds in a
// template's block is dependent exactly when the argument of add_base depends on a template parameter. Here the
// block depends on T (it names the class), but the helper's add_base argument does not: Fixed is an ordinary base,
// found unqualified. The fork falls back to "the block depends on T" for a call outside the block, so it reports
// "explicit qualification required" for fixed_v.
#include <meta>
using namespace std::meta;
struct Fixed { int fixed_v = 2; };
consteval void add_fixed(info c) { add_base(c, ^^Fixed); }
template <class T> struct A {
  consteval { add_fixed(^^A); }
  consteval { queue_injection(^^{ int g() { return fixed_v; } }); }
};
int r = A<int>{}.g();
