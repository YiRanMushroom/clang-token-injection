// Spec 3a.2, 4.3 (NATIVE-6): with -fexperimental-macro-support a part of a
// template that calls a native function is read at each instantiation, so
// each specialization runs its own call; without it the part is read once,
// at the definition, and the call runs once.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile ct.cppm -o ct-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c ct-native.pcm -o ct-native.o
// RUN: %clangxx %{cxx-stdlib} -shared ct-native.o -o libct%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile ct.cppm -o ct.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fmodule-file=ct=ct.pcm -fnative-module-file=ct-native.pcm \
// RUN:   -fnative-macro-lib=./libct%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify=once main.cpp
// The same with the option: both versions of the module are built with it.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fexperimental-macro-support -Xclang -fgcpp-native-build \
// RUN:   --precompile ct.cppm -o ct-native-p.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fexperimental-macro-support -fPIC -c ct-native-p.pcm -o ct-native-p.o
// RUN: %clangxx %{cxx-stdlib} -shared ct-native-p.o -o libctp%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fexperimental-macro-support --precompile ct.cppm -o ct-p.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fexperimental-macro-support -fmodule-file=ct=ct-p.pcm \
// RUN:   -fnative-module-file=ct-native-p.pcm -fnative-macro-lib=./libctp%pluginext \
// RUN:   -fnative-cache-path=%t/cache-p -fsyntax-only -Xclang -verify=each \
// RUN:   -DEACH main.cpp

//--- ct.cppm
native target module;
#include <meta>
#include <gtl/native>
export native target module ct;
namespace ct {
@gtl::native_only int N = 0;
@gtl::native_eval int next() { return ++N; }
}

//--- main.cpp
// once-no-diagnostics
// each-no-diagnostics
import ct;
template <class T> struct S { static constexpr int id = ct::next(); };
#ifdef EACH
static_assert(S<int>::id != S<long>::id);
#else
static_assert(S<int>::id == S<long>::id);
#endif
