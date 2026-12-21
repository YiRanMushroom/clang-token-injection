// recon/spec/behavior.md 4.3: a native call runs only in a constant evaluation
// that C++ requires. The constant-initialization check of a local reference
// (or const variable) that is not constexpr is an evaluation the compiler
// only tries: the call does not run there, so the native code runs once,
// when the consteval block runs. Outside an immediate function context the
// call is an immediate invocation, which runs it once: the variable then has
// constant initialization and is usable in constant expressions.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile cnt.cppm -o cnt-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c cnt-native.pcm -o cnt-native.o
// RUN: %clangxx %{cxx-stdlib} -shared cnt-native.o -o libcnt%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile cnt.cppm -o cnt.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fmodule-file=cnt=cnt.pcm -fnative-module-file=cnt-native.pcm \
// RUN:   -fnative-macro-lib=./libcnt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fmodule-file=cnt=cnt.pcm -fnative-module-file=cnt-native.pcm \
// RUN:   -fnative-macro-lib=./libcnt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify templates.cpp
// The same in the helper process.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=isolated \
// RUN:   -fmodule-file=cnt=cnt.pcm -fnative-module-file=cnt-native.pcm \
// RUN:   -fnative-macro-lib=./libcnt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp

//--- cnt.cppm
native target module;
#include <string>
#include <vector>
#include <gtl/native>
export target native module cnt;
namespace cnt {
// Each returns how many times it has run in this compilation.
@gtl::native_eval export int tick() {
  static int n = 0;
  return ++n;
}
@gtl::native_eval export int len(std::string s) { return int(s.size()); }
@gtl::native_eval export std::vector<int> ticks() {
  static int n = 0;
  ++n;
  return {n, n};
}
}

//--- templates.cpp
// expected-no-diagnostics
// In a class, a class template and a variable template: each specialization
// runs the call once, the template's own call once where it is defined.
#include <string>
import cnt;

struct K { static const int k = cnt::len("ab"); };
static_assert(K::k == 2);
template <class T> struct S {
  static const int k = cnt::len("ab");
  static const int dk = cnt::len(std::string(sizeof(T), 'x'));
  static const int m;
};
template <class T> const int S<T>::m = cnt::len("abc");
static_assert(S<int>::k == 2 && S<int>::dk == int(sizeof(int)));
int arr[S<char>::m];
static_assert(sizeof(arr) == 3 * sizeof(int));
template <class T> const int vd = cnt::len(std::string(sizeof(T), 'x'));
static_assert(vd<double> == int(sizeof(double)));
template <class T> const int vt = cnt::tick() + int(sizeof(T)) - 1;
static_assert(vt<char> == 1 && vt<char> == 1 && vt<int> == 4);
static_assert(cnt::tick() == 2);

//--- main.cpp
// expected-no-diagnostics
#include <vector>
import cnt;

// The block runs tick once; the check of r while the block is parsed does not.
consteval { const int &r = cnt::tick(); (void)r; }
static_assert(cnt::tick() == 2);

// The range of a for statement is such a local reference.
consteval {
  for (int v : cnt::ticks())
    (void)v;
}
static_assert(cnt::ticks()[0] == 2);

// A const int that is not constexpr: the same.
consteval { const int x = cnt::tick(); (void)x; }
static_assert(cnt::tick() == 4);

const int n = cnt::tick();
int arr[n];
static_assert(sizeof(arr) == 5 * sizeof(int));
int local() {
  const int l = cnt::tick();
  static_assert(l == 6);
  return l;
}
static_assert(cnt::tick() == 7);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile cnt.cppm -o cnt-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c cnt-native.pcm -o cnt-native.o
// RUN: %clangxx %{cxx-stdlib} -shared cnt-native.o -o libcnt%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile cnt.cppm -o cnt.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fmodule-file=cnt=cnt.pcm -fnative-module-file=cnt-native.pcm \
// RUN:   -fnative-macro-lib=./libcnt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=isolated \
// RUN:   -fmodule-file=cnt=cnt.pcm -fnative-module-file=cnt-native.pcm \
// RUN:   -fnative-macro-lib=./libcnt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
