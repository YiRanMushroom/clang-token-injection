// @gtl::native_eval on a declaration without a body in the module interface:
// the definition is in a native implementation unit, so the interface needs
// no #ifdef __GCPP_NATIVE__. The target version is the same consteval
// declaration as for a definition; the native library links the definition.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// The native version: the interface and the implementation unit, linked into
// the native library.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile upper.cppm -o upper-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c upper-native.pcm -o upper-native.o
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -fgcpp-native-build -fmodule-file=upper=upper-native.pcm \
// RUN:   -fPIC -c upper-impl.cpp -o upper-impl.o
// RUN: %clangxx %{cxx-stdlib} -shared upper-native.o upper-impl.o -o libupper%pluginext
// The target version, and the program whose calls run natively.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile upper.cppm -o upper.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fmodule-file=upper=upper.pcm -fnative-module-file=upper-native.pcm \
// RUN:   -fnative-macro-lib=./libupper%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp

//--- upper.cppm
native target module;
#include <meta>
#include <string>
#include <gtl/native>
export target native module upper;
namespace txt {
@gtl::native_eval std::string shout(std::string s);
@gtl::native_eval({.export_from_target = false}) int length_impl(std::string s);
export consteval int length(const char *s) { return length_impl(s); }
}

//--- upper-impl.cpp
native module;
#include <string>
native module upper;
namespace txt {
std::string shout(std::string s) {
  for (char &c : s)
    if (c >= 'a' && c <= 'z')
      c -= 'a' - 'A';
  return s + "!";
}
int length_impl(std::string s) { return s.size(); }
}

//--- main.cpp
// expected-no-diagnostics
#include <string>
import upper;
static_assert(txt::shout("abc") == "ABC!");
static_assert(txt::length("four") == 4);
