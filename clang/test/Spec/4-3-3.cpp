// recon/spec/behavior.md 4.3, example 3: the metafunctions the two decorators
// expand to, native_consteval_as and native_consteval_implementation_as, can
// be used directly.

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
#include <string_view>
export native module geo;
using namespace std::meta;
consteval decorator_result impl(info f) { return native_consteval_implementation_as(f, "geo::twice"); }
@impl export int twice_impl(int x) { return 2 * x; }

//--- main.cpp
// expected-no-diagnostics
#include <meta>
#include <string_view>
using namespace std::meta;
// Both are the functions the synopsis declares.
static_assert(is_function(^^std::meta::native_consteval_as) && is_function(^^std::meta::native_consteval_implementation_as));
static_assert(type_of(^^std::meta::native_consteval_as) == (^^decorator_result(info, std::string_view)) &&
              type_of(^^std::meta::native_consteval_implementation_as) == ^^decorator_result(info, std::string_view));
consteval decorator_result nc(info f) { return native_consteval_as(f, "geo::twice"); }
@nc consteval int two_times(int);
static_assert(two_times(21) == 42);
