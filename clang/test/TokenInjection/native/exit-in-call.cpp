// Native code that ends the process in a call (exit(0) included) ends the
// compilation with an error at the call, and no output: it ended it with
// status 0 and no object file, which a build takes for success.

// REQUIRES: cxx-stdlib, plugins
// UNSUPPORTED: system-windows
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile bye.cppm -o bye.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c bye.pcm -o bye.o
// RUN: %clangxx %{cxx-stdlib} -shared bye.o -o libbye%pluginext
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=bye.pcm \
// RUN:   -fnative-macro-lib=./libbye%pluginext -fnative-cache-path=%t/cache \
// RUN:   -c main.cpp -o main.o 2>&1 | FileCheck %s --check-prefix=INPROC
// RUN: not ls main.o
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=bye.pcm \
// RUN:   -fnative-macro-lib=./libbye%pluginext -fnative-cache-path=%t/cache \
// RUN:   -c main.cpp -o main.o 2>&1 | FileCheck %s --check-prefix=ISOLATED
// RUN: not ls main.o

// INPROC: main.cpp:12:19: error: the native call of 'bye::bye' ended the compiler (the native code exited)
// ISOLATED: main.cpp:12:19: error: the native call of 'bye::bye' ended the helper process (the native code crashed or exited)

//--- bye.cppm
module;
#include <meta>
#include <cstdlib>
export module bye;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

export namespace bye {
@impl int bye() { std::exit(0); }
} // namespace bye

//--- main.cpp
#include <meta>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace bye {
@nc consteval int bye();
} // namespace bye

int before() { return 1; }
constexpr int v = bye::bye();
int main() { return v; }
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile bye.cppm -o bye.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c bye.pcm -o bye.o
// RUN: %clangxx %{cxx-stdlib} -shared bye.o -o libbye%pluginext
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=bye.pcm \
// RUN:   -fnative-macro-lib=./libbye%pluginext -fnative-cache-path=%t/cache \
// RUN:   -c main.cpp -o main.o 2>&1 | FileCheck %s --check-prefix=INPROC
// RUN: not ls main.o
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=bye.pcm \
// RUN:   -fnative-macro-lib=./libbye%pluginext -fnative-cache-path=%t/cache \
// RUN:   -c main.cpp -o main.o 2>&1 | FileCheck %s --check-prefix=ISOLATED
// RUN: not ls main.o
