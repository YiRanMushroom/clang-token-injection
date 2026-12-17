// Spec 3a (P-MODULE-TEMPLATE-PRIVATE-NAMES): template code of a named module
// read at an instantiation in an importer sees the module's declarations
// that are not exported, as its definition does: a function body with a
// block, a block's own code, and the tokens a block injects. The importer's
// own code still does not see them.
// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile %t/m.cppm -o %t/r.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -fmodule-file=m=%t/r.pcm -Xclang -verify %t/use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile %t/m.cppm -o %t/p.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -fmodule-file=m=%t/p.pcm -Xclang -verify %t/use.cpp

//--- m.cppm
module;
#include <meta>
export module m;
consteval int helper() { return 7; }
namespace inner { consteval int twice(int x) { return 2 * x; } }
export template <class T> constexpr int body() { consteval { } return helper(); }
export template <class T> constexpr int block() {
  int r = 1;
  consteval { (void)helper(); std::meta::queue_injection(^^{ r = helper(); }); }
  return r;
}
export template <class T> constexpr int paren() {
  return (consteval { std::meta::queue_injection(^^{ inner::twice(helper()) }); });
}

//--- use.cpp
import m;
static_assert(body<int>() == 7 && block<int>() == 7 && paren<int>() == 14);
int x = helper(); // expected-error {{declaration of 'helper' must be imported from module 'm' before it is required}}
                  // expected-note@m.cppm:4 {{declaration here is not visible}}
