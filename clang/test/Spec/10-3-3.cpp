// recon/spec/behavior.md 10.3, example 3: adding a base does not change members already parsed;
// bodies, parsed after the class is complete, find the names of the new base.

// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -verify %s -o %t
// RUN: %t

// expected-no-diagnostics
#include <meta>
#include <type_traits>
using namespace std::meta;

using T = int;
struct Named { using T = long; };
consteval decorator_result named(info c) { add_base(c, ^^Named); return keep(); }

@named struct F {
  T x;                           // int: parsed before Named became a base, and it stays int
  int size() { return sizeof(T); }   // sizeof(long): bodies are parsed after the class is complete,
};                                   //   when Named::T is found

static_assert(std::is_same_v<decltype(F::x), int>);
static_assert(std::is_base_of_v<Named, F>);

int main() { return F{}.size() == sizeof(long) ? 0 : 1; }
