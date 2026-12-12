// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection --precompile m.cppm -o m.pcm
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -fmodule-file=m=m.pcm main.cpp m.o -o main
// RUN: ./main

// A variable whose initializer calls a consteval function (the range of an
// expansion statement over std::define_static_array) keeps its value in the
// module file: the call is not evaluated again, nor emitted, where the module
// is compiled to code (FIX-FE-MODULE-EXPANSION-IMMEDIATE).

//--- m.cppm
module;
#include <meta>
#include <vector>
export module m;
export int g() {
  int r = 0;
  template for (constexpr int i : std::define_static_array(std::vector<int>{1, 2}))
    r += i;
  return r;
}
struct A { int a; };
struct B { int b; long c; };
struct C : A, B {};
template <class T> int base_sizes() {
  int n = 0;
  template for (constexpr std::meta::info b : std::define_static_array(
                    bases_of(^^T, std::meta::access_context::unchecked())))
    n += sizeof(typename [:type_of(b):]);
  return n;
}
export int h() { return base_sizes<C>(); }

//--- main.cpp
import m;
int main() { return g() == 3 && h() == 4 + 16 ? 0 : 1; }
