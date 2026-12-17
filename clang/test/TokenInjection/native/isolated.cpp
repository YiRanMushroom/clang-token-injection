// -fnative-calls=isolated: native calls run in a separate process
// (clang-native-helper). Native code that crashes ends that process, not the
// compiler: the call is an error, and the next call starts a new helper, in
// which the native code's state starts again.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile st.cppm -o st.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c st.pcm -o st.o
// RUN: %clangxx %{cxx-stdlib} -shared st.o -o libst%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=st.pcm \
// RUN:   -fnative-macro-lib=./libst%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// The helper gets the library directories, made absolute.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=st.pcm -fnative-library-dir=dlls \
// RUN:   -fnative-macro-lib=./libst%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// Relative native paths are taken from the compilation working directory
// (-working-directory=, as clangd sets it for each command), not from the
// directory the compiler runs in:
// RUN: cd %S && %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fdecorators -fnative-calls=isolated -working-directory=%t -fnative-module-file=st.pcm \
// RUN:   -fnative-macro-lib=./libst%pluginext -fnative-cache-path=cache2 \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: test -d %t/cache2

//--- st.cppm
module;
#include <meta>
#include <string>
export module st;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

int calls = 0;

export namespace st {
@impl int count() { return ++calls; }
@impl std::string twice(std::string s) { return s + s; }
@impl int crash(int x) {
  if (x)
    *static_cast<volatile int *>(nullptr) = x;
  return x;
}
} // namespace st

//--- main.cpp
#include <meta>
#include <string>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace st {
@nc consteval int count();
@nc consteval std::string twice(std::string);
@nc consteval int crash(int);
} // namespace st

static_assert(st::twice("ab") == "abab");
// One helper keeps the native code's state from call to call.
static_assert(st::count() == 1);
static_assert(st::count() == 2);
static_assert(st::crash(0) == 0);

static_assert(st::crash(1) == 1); // expected-error {{not an integral constant expression}} \
  // expected-error {{the native call of 'st::crash' ended the helper process}}

// A new helper: the state starts again.
static_assert(st::count() == 1);

// expected-note@*:* 0+ {{}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile st.cppm -o st.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c st.pcm -o st.o
// RUN: %clangxx %{cxx-stdlib} -shared st.o -o libst%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=st.pcm \
// RUN:   -fnative-macro-lib=./libst%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=st.pcm -fnative-library-dir=dlls \
// RUN:   -fnative-macro-lib=./libst%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: cd %S && %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   -fdecorators -fnative-calls=isolated -working-directory=%t -fnative-module-file=st.pcm \
// RUN:   -fnative-macro-lib=./libst%pluginext -fnative-cache-path=cache2 \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: test -d %t/cache2
