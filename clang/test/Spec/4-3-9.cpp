// recon/spec/behavior.md 4.3, example 9: templates. The template arguments
// are passed along, the deduced ones too: a type argument is looked up by
// its name in the native code, a value argument is sent.

// REQUIRES: cxx-stdlib, plugins
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fmodule-version=native -fnative-machine -c num.cppm -o num.n.o -fmodule-output=num.n.pcm
// RUN: %clangxx %{cxx-stdlib} -fnative-machine -shared num.n.o -o libnum%pluginext
// RUN: %{cc} -fnative-module-file=num.n.pcm -fnative-macro-lib=./libnum%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
//--- num.cppm
native module;
#include <meta>
#include <cmath>
#include <format>
#include <string>
#include <vector>
export native module num;
using namespace std::meta;
export template <class T> using vec = std::vector<T>;
export {
@native_consteval_implementation template <class T, int N> double norm(vec<T> v, int k) {   // native
  double s = 0;
  for (int i = 0; i != N; ++i) s += std::pow(std::abs(double(v[i])), k);
  return std::pow(s, 1.0 / k);
}
@native_consteval_implementation template <class... Args> std::string const_fmt(std::string fmt, Args... args) {
  return std::vformat(fmt, std::make_format_args(args...));
}
}

//--- main.cpp
// expected-no-diagnostics
#include <meta>
#include <string>
#include <vector>
using namespace std::meta;
template <class T> using vec = std::vector<T>;
@native_consteval template <class T, int N> consteval double norm(vec<T> v, int k);     // the program
#define v (vec<double>{3, 4, 0})

static_assert(norm<double, 3>(v, 2) == 5.0);
// the native norm<double, 3> is instantiated: `double` is looked up there, 3 is sent over; then (v, 2) is sent

@native_consteval template <class... Args> consteval std::string const_fmt(std::string fmt, Args... args);
static_assert(const_fmt("{} {}", 1, 2.5) == "1 2.5");      // the native const_fmt<int, double>
