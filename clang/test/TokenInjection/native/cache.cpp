// recon/spec/behavior.md 4.1: what is generated is kept in -fnative-cache-path=
// and reused by later compilations; a changed module file or library is
// seen: the native code is rebuilt from it.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -DV=1 --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib} -shared m.o -o libm%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=m.pcm -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify -DV=1 main.cpp
// RUN: ls %t/cache/lib | count 2
// The headers every generated unit includes first are precompiled once, for
// both units.
// RUN: ls %t/cache/obj/*.pch | count 1
// The same compilation again: everything comes from the cache.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=m.pcm -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify -DV=1 main.cpp
// RUN: ls %t/cache/lib | count 2
// Options that change only what the compilation reports are not given to the
// native builds: with them it is the same, everything from the cache.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=m.pcm -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify -DV=1 main.cpp \
// RUN:   -ftime-trace=%t/trace.json -fconsteval-profile -fno-color-diagnostics \
// RUN:   -Wno-unused-value -ferror-limit=5
// RUN: ls %t/cache/lib | count 2
// RUN: ls %t/cache/obj/*.pch | count 1
// The module changes (a template body, which the generated code instantiates,
// and a function body, which is in the library): both are seen.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -DV=2 --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib} -shared m.o -o libm%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=m.pcm -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify -DV=2 main.cpp
// The precompiled header does not depend on the module: the same one is used.
// RUN: ls %t/cache/obj/*.pch | count 1

//--- m.cppm
module;
#include <meta>
export module m;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

export namespace m {
@impl int f() { return V; }
@impl template <class T> int g(T t) { return int(sizeof(T)) * V + int(t); }
} // namespace m

//--- main.cpp
// expected-no-diagnostics
#include <meta>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace m {
@nc consteval int f();
@nc template <class T> consteval int g(T t);
} // namespace m

static_assert(m::f() == V);
static_assert(m::g(1) == 4 * V + 1);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -DV=1 --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib} -shared m.o -o libm%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=m.pcm -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify -DV=1 main.cpp
// RUN: ls %t/cache/lib | count 2
// RUN: ls %t/cache/obj/*.pch | count 1
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=m.pcm -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify -DV=1 main.cpp
// RUN: ls %t/cache/lib | count 2
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=m.pcm -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify -DV=1 main.cpp \
// RUN:   -ftime-trace=%t/trace.json -fconsteval-profile -fno-color-diagnostics \
// RUN:   -Wno-unused-value -ferror-limit=5
// RUN: ls %t/cache/lib | count 2
// RUN: ls %t/cache/obj/*.pch | count 1
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -DV=2 --precompile m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c m.pcm -o m.o
// RUN: %clangxx %{cxx-stdlib} -shared m.o -o libm%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=m.pcm -fnative-macro-lib=./libm%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify -DV=2 main.cpp
// RUN: ls %t/cache/obj/*.pch | count 1
