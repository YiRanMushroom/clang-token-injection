// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexpansion-depth=4 -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec: nesting of injection deeper than the limit (-fexpansion-depth=N).
#include <meta>
using namespace std::meta;

consteval token_sequence nest(int n) {
  if (n == 0)
    return ^^{ 1 };
  return ^^{ (consteval { queue_injection(nest(\(reflect_constant(n - 1)))); }) };
}
constexpr int ok = (consteval { queue_injection(nest(2)); });
constexpr int deep = (consteval { queue_injection(nest(6)); }); // expected-error {{nested macro expansions and injections exceeded maximum depth of 4}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexpansion-depth=4 -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
