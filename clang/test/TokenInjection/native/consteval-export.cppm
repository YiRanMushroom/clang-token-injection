// A decorator that gives an exported declaration its body (here
// @native_consteval, recon/spec/behavior.md 4.3): the body is parsed in the
// export declaration, which ends before the decorators run (7.3).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fdecorators --precompile %s -o %t.pcm

module;
#include <meta>
export module geo;
namespace geo {
@std::meta::native_consteval export consteval int perimeter(int w, int h);
export {
  @std::meta::native_consteval consteval int area(int w, int h);
}
}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   -fdecorators --precompile %s -o %t.pcm
