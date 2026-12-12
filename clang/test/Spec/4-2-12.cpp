// recon/spec/behavior.md 4.2, example 12: a reference type is sent through a
// user-defined wire and translate_wire, so a parameter can be written
// const T& and passed by value.

// REQUIRES: cxx-stdlib, plugins
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fmodule-version=native -fnative-machine -c geo.cppm -o geo.n.o -fmodule-output=geo.n.pcm
// RUN: %clangxx %{cxx-stdlib} -fnative-machine -shared geo.n.o -o libgeo%pluginext
// RUN: %{cc} -fnative-module-file=geo.n.pcm -fnative-macro-lib=./libgeo%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
//--- geo.cppm
native module;
#include <meta>
#include <vector>
export native module geo;
using namespace std::meta;
@wire export struct shape { std::vector<double> sides; };
@native_consteval_implementation export double len(shape s) {         // native side
  double l = 0;
  for (double d : s.sides) l += d;
  return l;
}

//--- main.cpp
// expected-no-diagnostics
#include <meta>
#include <vector>
using namespace std::meta;
@wire struct shape { std::vector<double> sides; };
template <> struct std::meta::wire<const shape&> {
  static constexpr wire_data to(const shape& s) { return wire<shape>::to(s); }
};
template <> struct std::meta::translate_wire<const shape&> { using type = shape; };

@native_consteval consteval double len(const shape& s);               // compiler side
static_assert(len(shape{{3, 4, 5}}) == 12);
