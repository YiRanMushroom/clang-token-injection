// recon/spec/behavior.md 4.2, example 10: translate_wire. A std::string_view
// argument is read as std::string in the native code: as a parameter and as
// a template type argument. It cannot be returned.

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
// native side
export {
@native_consteval_implementation int count(std::string s) { return int(s.size()); }
@native_consteval_implementation template <class T> int text_size(T t) { return int(t.size()); }
}

//--- main.cpp
#include <meta>
#include <string>
#include <string_view>
using namespace std::meta;
// compiler side
@native_consteval consteval int count(std::string_view s);
@native_consteval template <class T> consteval int text_size(T t);

// expected-note@*:* 0+ {{}}
static_assert(count("abc") == 3);
static_assert(text_size(std::string_view("ab")) == 2);     // the native code instantiates text_size<std::string>
// T = const char*, a type argument of pointer type, is replaced by its
// translate_wire type as a function argument is (review item [3.16]); the
// user defines both, the library defines none.
template <> struct std::meta::wire<const char*> {
  static constexpr wire_data to(const char* s) { return wire_data(std::string_view(s)); }
};
template <> struct std::meta::translate_wire<const char*> { using type = std::string; };
static_assert(text_size("abcd") == 4);                     // the native text_size<std::string>
@native_consteval consteval std::string_view name();       // expected-error {{cannot return value of type 'std::basic_string_view<char>' from native function 'name'}}
