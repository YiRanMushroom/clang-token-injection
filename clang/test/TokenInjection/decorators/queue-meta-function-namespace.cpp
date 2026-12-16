// Spec 15.3, 7.5 (DECO-6): queue_meta_function applies a metafunction to a
// namespace or a namespace alias, which can be decorated, as to any other
// entity. Both modes.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
#include <meta>
using namespace std::meta;
consteval decorator_result fac(info c) {
  return define_outside(^^{ constexpr int \(id("after_", identifier_of(c))) = 1; });
}
consteval void fin(info c) {
  queue_injection(^^::, ^^{ constexpr int \(id("fin_", identifier_of(c))) = 2; });
}
consteval decorator_result fd(info) { return on_finalize(^^fin); }
namespace NS { }
namespace AL = NS;
consteval {
  queue_meta_function(^^NS, ^^fac);
  queue_meta_function(^^AL, ^^fac);
}
consteval { queue_meta_function(^^NS, ^^fd); }
static_assert(after_NS + after_AL == 2);
static_assert(fin_NS == 2);
