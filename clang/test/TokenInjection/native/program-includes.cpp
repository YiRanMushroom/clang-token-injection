// recon/spec/behavior.md 4.1: the native code is built for the machine that
// compiles, whatever the program is compiled for. The generated translation
// unit finds its headers where the native module found them (the module file
// records its header search paths), not with the program's include options,
// which are for the program's target. Here the program's -isystem directory
// has headers that the generated translation unit includes and the program
// does not: they must not be found.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile geo.cppm -o geo.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c geo.pcm -o geo.o
// RUN: %clangxx %{cxx-stdlib} -shared geo.o -o libgeo%pluginext
// RUN: %clang %{cxx-stdlib} -isystem %t/program -std=c++26 -freflection \
// RUN:   -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=geo.pcm -fnative-macro-lib=./libgeo%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp

//--- program/forward_list
#error "the program's include directory reached the native code"

//--- program/deque
#error "the program's include directory reached the native code"

//--- geo.cppm
module;
#include <meta>
export module geo;
using namespace std::meta;
export namespace geo {
@native_consteval_implementation int sides(int corners) { return corners; }
}

//--- main.cpp
// expected-no-diagnostics
#include <meta>
using namespace std::meta;
namespace geo { @native_consteval consteval int sides(int); }
static_assert(geo::sides(4) == 4);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile geo.cppm -o geo.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c geo.pcm -o geo.o
// RUN: %clangxx %{cxx-stdlib} -shared geo.o -o libgeo%pluginext
// RUN: %clang %{cxx-stdlib} -isystem %t/program -std=c++26 -freflection \
// RUN:   -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=geo.pcm -fnative-macro-lib=./libgeo%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
