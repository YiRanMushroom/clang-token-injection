// recon/spec/behavior.md 4.4, example 1: token sequences in native code. The
// program passes ^^{ ... }, the native function receives and returns a
// std::meta::native::token_sequence, and the consteval caller injects it.

// REQUIRES: cxx-stdlib, plugins
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fmodule-version=native -fnative-machine -c gen.cppm -o gen.n.o -fmodule-output=gen.n.pcm
// RUN: %clangxx %{cxx-stdlib} -fnative-machine -shared gen.n.o -o libgen%pluginext
// RUN: %{cc} -fnative-module-file=gen.n.pcm -fnative-macro-lib=./libgen%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
//--- gen.cppm
native module;
#include <meta>
#include <gtl/tokens>
#include <string>
export native module gen;
// native version
@std::meta::native_consteval_implementation
export std::meta::native::token_sequence getters(std::meta::native::token_sequence fields) {
  using namespace std::meta::native;
  token_sequence out;
  for (auto f : gtl::split_commas(fields))
    out = out + tokenize("auto get_" + source_text_of(f) + "() const { return ") + f + tokenize("; }");
  return out;
}

//--- main.cpp
// expected-no-diagnostics
#include <meta>
#include <concepts>
using namespace std::meta;
// program
@std::meta::native_consteval consteval std::meta::token_sequence getters(std::meta::token_sequence);
struct P { int x, y; consteval { queue_injection(getters(^^{ x, y })); } };   // P::get_x(), P::get_y()
static_assert(requires(const P p) { { p.get_x() } -> std::same_as<int>; { p.get_y() } -> std::same_as<int>; });
int use() { return P{1, 2}.get_x() + P{1, 2}.get_y(); }
