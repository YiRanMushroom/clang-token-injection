// recon/spec/behavior.md 4.2, 4.3: a pointer type crosses only as an argument,
// through translate_wire, when the user defines wire<T> (with only to) and
// translate_wire<T>; the library defines none for const char*. It is never
// returned, and without translate_wire it does not cross. A template
// argument deduced as const char* is sent the same way.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile text.cppm -o text.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c text.pcm -o text.o
// RUN: %clangxx %{cxx-stdlib} -shared text.o -o libtext%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=text.pcm -fnative-macro-lib=./libtext%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=text.pcm -fnative-macro-lib=./libtext%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify \
// RUN:   -Xclang -verify-ignore-unexpected=note errors.cpp

//--- text.cppm
module;
#include <meta>
#include <string>
export module text;
using namespace std::meta;

export namespace text {
  @native_consteval_implementation int count(std::string s) { return int(s.size()); }
  @native_consteval_implementation
  template <class T> int len_of(T s) { return int(s.size()) * 10; }
}

//--- ptr.hpp
#include <meta>
#include <string>
#include <string_view>
using namespace std::meta;

template <> struct std::meta::wire<const char *> {
  static constexpr wire_data to(const char *s) { return wire_data(std::string_view(s)); }
};
template <> struct std::meta::translate_wire<const char *> { using type = std::string; };

//--- main.cpp
// expected-no-diagnostics
#include "ptr.hpp"

namespace text {
  @native_consteval consteval int count(const char *s);
  @native_consteval template <class T> consteval int len_of(T s);
}
static_assert(text::count("abcd") == 4);
static_assert(text::len_of("abc") == 30);   // T = const char*

//--- errors.cpp
#include "ptr.hpp"

namespace text {
  // expected-error@*:* {{the return type 'const char *' is a pointer: a pointer cannot be returned}}
  @native_consteval consteval const char *name();
  // expected-error@*:* {{the parameter type 'int *' is a pointer: it crosses only through std::meta::translate_wire<int *>, which is not defined}}
  @native_consteval consteval int first(int *p);
  @native_consteval template <class T> consteval T echo(int);
}
// expected-error@*:* {{native_consteval: a pointer cannot be returned}}
constexpr auto e = text::echo<const char *>(1);
