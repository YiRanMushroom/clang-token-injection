// recon/spec/behavior.md 4.5, -fnative-library-dir=: on Windows the
// libraries of native code find the DLLs they need there, for their own
// load: the compiler's PATH stays as it was (clangd runs compilations with
// different directories in one process).

// REQUIRES: system-windows, cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile env.cppm -o env-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -c env-native.pcm -o env-native.o
// RUN: %clangxx %{cxx-stdlib} -shared env-native.o -o libenv%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile env.cppm -o env.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fmodule-file=env=env.pcm -fnative-module-file=env-native.pcm \
// RUN:   -fnative-macro-lib=./libenv%pluginext -fnative-library-dir=n5-dlls \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp

//--- env.cppm
native target module;
#include <cstdlib>
#include <meta>
#include <string>
#include <gtl/native>
export target native module env;
@gtl::native_eval export std::string path_var() {
  const char *P = std::getenv("PATH");
  return P ? P : "";
}

//--- main.cpp
// expected-no-diagnostics
#include <string>
import env;
static_assert(!path_var().contains("n5-dlls"));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile env.cppm -o env-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -c env-native.pcm -o env-native.o
// RUN: %clangxx %{cxx-stdlib} -shared env-native.o -o libenv%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile env.cppm -o env.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fmodule-file=env=env.pcm -fnative-module-file=env-native.pcm \
// RUN:   -fnative-macro-lib=./libenv%pluginext -fnative-library-dir=n5-dlls \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
