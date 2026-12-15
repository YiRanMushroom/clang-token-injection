// recon/spec/behavior.md 9.2 (SPEC-FE-REVIEW-1213): define_outside of a member that is not a class goes
// to namespace scope after the outermost class; of a declaration that is not a definition, right after
// it, without waiting for a definition (review [3.8]): tokens that need the definition fail there.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
// A member that is not a class: at namespace scope, after the outermost class (complete there).
consteval decorator_result after(info m) {
  return define_outside(^^{ constexpr unsigned \(id("after_", identifier_of(m))) = sizeof(\(parent_of(m))); });
}
namespace n {
  struct G { @after int v; int w; };
  static_assert(after_v == sizeof(G));
  struct Outer { struct Mid { @after int deep; }; int z; };
  static_assert(after_deep == sizeof(Outer::Mid) && sizeof(Outer) > 0);
}
// A declaration that is not a definition: right after it.
consteval decorator_result fac(info c) {
  return define_outside(^^{ \(c) *\(id("make_", identifier_of(c)))(); });
}
@fac struct L2;
L2 *p2 = make_L2();
struct L2 { int a, b; };
// With no definition in the translation unit: the same.
@fac struct L3;
L3 *p3 = make_L3();
// Tokens that need the definition fail there, as when written by hand.
consteval decorator_result size(info c) {
  return define_outside(^^{ constexpr unsigned \(id("size_", identifier_of(c))) = sizeof(\(c)); }); // expected-error {{incomplete type}}
}
@size struct L4;
struct L4 { int a; };
