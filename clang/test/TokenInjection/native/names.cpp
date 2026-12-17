// recon/spec/behavior.md 4.3, Matching: a function is known under its own
// qualified name; a name argument says under which name this function is
// known and declares that name as another name for it, on either side.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile fast.cppm -o fast.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c fast.pcm -o fast.o
// RUN: %clangxx %{cxx-stdlib} -shared fast.o -o libfast%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=fast.pcm -fnative-macro-lib=./libfast%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp

//--- fast.cppm
module;
#include <meta>
export module fast;

consteval std::meta::decorator_result as_area(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "geo::area");
}

export namespace fast {
// This function is known as geo::area; geo::area(s) is a call of it.
@as_area int area_impl(int side) { return side * side; }
int use_alias(int s) { return geo::area(s) + 1; }
} // namespace fast

//--- main.cpp
#include <meta>
// expected-no-diagnostics

consteval std::meta::decorator_result nc_geo(std::meta::info f) {
  return std::meta::native_consteval_as(f, "geo::area");
}

namespace app {
// Calling app::a runs fast::area_impl.
@nc_geo consteval int a(int);
} // namespace app

static_assert(app::a(3) == 9);
static_assert(geo::area(4) == 16); // the other name, declared by the decorator
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile fast.cppm -o fast.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c fast.pcm -o fast.o
// RUN: %clangxx %{cxx-stdlib} -shared fast.o -o libfast%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=fast.pcm -fnative-macro-lib=./libfast%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
