// recon/spec/behavior.md 4.3, 4.5: a native-only module (gen) imports a
// module with both versions (text): gen's native version imports text's
// target version (text@for-native). A call declared outside any module runs
// a native implementation of either module. Its generated unit imports the
// native version that has the function (the module file names its
// implementations, record NATIVE_IMPLEMENTATIONS), not every native version
// given: one unit would have seen both versions of text. Once, the
// generated unit of two() crashed the native compiler.

// REQUIRES: cxx-stdlib, plugins
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fnative-machine -c text.cppm -o text.fn.o -fmodule-output=text.fn.pcm
// RUN: %{cc} -fmodule-version=native -fnative-machine -c text.cppm -o text.n.o \
// RUN:   -fmodule-output=text.n.pcm
// RUN: %{cc} -fmodule-version=native -fnative-machine -c gen.cppm -o gen.n.o \
// RUN:   -fmodule-output=gen.n.pcm -fmodule-file=text@for-native=text.fn.pcm
// RUN: %clangxx %{cxx-stdlib} -fnative-machine -shared text.n.o gen.n.o text.fn.o \
// RUN:   -o libapp%pluginext
// RUN: %{cc} -fnative-module-file=text.n.pcm -fnative-module-file=gen.n.pcm \
// RUN:   -fnative-macro-lib=./libapp%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp

//--- text.cppm
native target module;
#include <meta>
export native target module text;
#ifdef __GCPP_NATIVE__
@std::meta::native_consteval_implementation export int one() { return 1; }
#else
@std::meta::native_consteval export consteval int one();
#endif

//--- gen.cppm
native module;
#include <meta>
export native module gen;
import text;
@std::meta::native_consteval_implementation export int two() { return 2; }

//--- main.cpp
// expected-no-diagnostics
#include <meta>
@std::meta::native_consteval consteval int one();
@std::meta::native_consteval consteval int two();
static_assert(two() == 2);
static_assert(one() == 1);
