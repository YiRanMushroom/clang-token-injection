// REQUIRES: cxx-stdlib, plugins
// The permissive version: a class template's members and a variable
// template's initializer are read at each instantiation, so a native call in
// them runs once for each specialization, and not in the template itself.
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fexperimental-macro-support -Xclang -fgcpp-native-build \
// RUN:   --precompile cnt.cppm -o cnt-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fexperimental-macro-support -fPIC -c cnt-native.pcm -o cnt-native.o
// RUN: %clangxx %{cxx-stdlib} -shared cnt-native.o -o libcnt%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fexperimental-macro-support --precompile cnt.cppm -o cnt.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fexperimental-macro-support \
// RUN:   -fmodule-file=cnt=cnt.pcm -fnative-module-file=cnt-native.pcm \
// RUN:   -fnative-macro-lib=./libcnt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify templates.cpp

//--- cnt.cppm
native target module;
#include <string>
#include <gtl/native>
export target native module cnt;
namespace cnt {
// Returns how many times it has run in this compilation.
@gtl::native_eval export int tick() {
  static int n = 0;
  return ++n;
}
@gtl::native_eval export int len(std::string s) { return int(s.size()); }
}

//--- templates.cpp
// expected-no-diagnostics
#include <string>
import cnt;

// Read where a static_assert needs the class: the initializers are the
// members' own constant initializers, not part of the condition.
template <class T> struct S {
  static const int k = cnt::len("ab");
  static const int dk = cnt::len(std::string(sizeof(T), 'x'));
};
static_assert(S<int>::k == 2 && S<int>::dk == int(sizeof(int)));

template <class T> const int vt = cnt::tick() + int(sizeof(T)) - 1;
static_assert(cnt::tick() == 1);
static_assert(vt<char> == 2 && vt<char> == 2 && vt<int> == 6);
static_assert(cnt::tick() == 4);

// A function body read at the instantiation runs its call once.
template <class T> int g() {
  constexpr int x = cnt::tick();
  return x;
}
template int g<int>();
static_assert(cnt::tick() == 6);
