// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -ast-print %s | FileCheck %s

// A splice made for an interpolated value or entity token is printed as what
// it designates (the initializer clangd shows on hover), not as
// [:<null expr>:].

#include <meta>
using namespace std::meta;

int target;
consteval void make(std::string_view n, int v) {
  queue_injection(^^{ constexpr int \(id(n)) = \(reflect_constant(v)); });
  queue_injection(^^{ int *\(id("answer_p")) = &\(^^target); });
}
consteval { make("answer", 42); }

// CHECK: constexpr int answer = 42;
// CHECK: int *answer_p = &target;
// CHECK-NOT: <null expr>
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -ast-print %s | FileCheck %s
