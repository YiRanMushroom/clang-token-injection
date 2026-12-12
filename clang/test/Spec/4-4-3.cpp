// recon/spec/behavior.md 4.4, example 3: a reflection as a parameter of a
// native function.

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
#include <string>
export native module gen;
using namespace std::meta::native;
// native: a reflection as a parameter
@std::meta::native_consteval_implementation
export std::string return_of(std::meta::native::info f) { return display_string_of(return_type_of(f)); }

//--- main.cpp
// expected-no-diagnostics
#include <meta>
#include <string>
// program
@std::meta::native_consteval consteval std::string return_of(std::meta::info);
double area(int);
static_assert(return_of(^^area) == "double");        // OK
