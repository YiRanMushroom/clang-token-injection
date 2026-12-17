// recon/spec/behavior.md 4.2, example 11: a pointer type is sent through a
// user-defined wire and translate_wire; it cannot be returned.

// REQUIRES: cxx-stdlib, plugins
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fmodule-version=native -fnative-machine -c text.cppm -o text.n.o -fmodule-output=text.n.pcm
// RUN: %clangxx %{cxx-stdlib} -fnative-machine -shared text.n.o -o libtext%pluginext
// RUN: %{cc} -fnative-module-file=text.n.pcm -fnative-macro-lib=./libtext%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
//--- text.cppm
native module;
#include <meta>
#include <string>
export native module text;
using namespace std::meta;
@native_consteval_implementation export int count(std::string s) { return int(s.size()); }    // native side

//--- main.cpp
#include <meta>
#include <string>
#include <string_view>
using namespace std::meta;
// expected-note@*:* 0+ {{}}
template <> struct std::meta::wire<const char*> {
  static constexpr wire_data to(const char* s) { return wire_data(std::string_view(s)); }
};
template <> struct std::meta::translate_wire<const char*> { using type = std::string; };

@native_consteval consteval int count(const char* s);                 // compiler side
static_assert(count("abcd") == 4);
@native_consteval consteval const char* name();                       // expected-error {{cannot return value of type 'const char *' from native function 'name'}}
