// recon/spec/behavior.md 4.2: translate_wire<T>. A type that can be written
// (wire<T>::to) but not read back as itself is read in the native code as
// translate_wire<T>::type: as a parameter, in the function's type when it is
// matched by name, and as a template type argument. Such a type cannot be
// returned. The library translates std::string_view (std::string) and
// std::span<T> (std::vector<T>). translate_wire is the compiler's only: the
// native code does not need it (lib::word's is in the program alone).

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
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note errors.cpp

//--- word.hpp
// Seen by both sides: a view type whose wire has only `to`.
#include <meta>
#include <string>
#include <string_view>
namespace lib {
struct word { const char *p; int n; };
}
template <> struct std::meta::wire<lib::word> {
  static constexpr wire_data to(const lib::word &w) {
    return wire_data(std::string_view(w.p, w.n));
  }
};

//--- text.cppm
module;
#include "word.hpp"
#include <span>
#include <vector>
export module text;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

export namespace lib { using lib::word; }

export namespace text {
  @impl int count(std::string s) { return int(s.size()); }
  @impl int total(std::vector<int> v) {
    int t = 0;
    for (int x : v) t += x;
    return t;
  }
  @impl template <class T> int text_size(T t) { return int(t.size()); }
  @impl int word_len(std::string s) { return int(s.size()) * 10; }
}

//--- main.cpp
// expected-no-diagnostics
#include "word.hpp"
#include <span>
#include <vector>
using namespace std::meta;

consteval decorator_result nc(info f) { return native_consteval_as(f, ""); }
consteval decorator_result impl(info f) {
  return native_consteval_implementation_as(f, "");
}

// The program translates lib::word; the native code has std::string.
template <> struct std::meta::translate_wire<lib::word> {
  using type = std::string;
};

namespace text {
  @nc consteval int count(std::string_view s);
  @nc consteval int total(std::span<const int> v);
  @nc template <class T> consteval int text_size(T t);
  @nc consteval int word_len(lib::word w);
}

static_assert(text::count("abc") == 3);
constexpr int xs[] = {1, 2, 3, 4};
static_assert(text::total(xs) == 10);
static_assert(text::text_size(std::string_view("ab")) == 2);   // text_size<std::string> natively
static_assert(text::text_size(std::string("abcd")) == 4);
static_assert(text::word_len(lib::word{"hello", 5}) == 50);    // translated by the program

//--- errors.cpp
#include <meta>
#include <span>
#include <string_view>
using namespace std::meta;

static_assert(!__wire_crosses<std::string_view> && __wire_sendable<std::string_view>);
static_assert(std::is_same_v<translate_wire<std::string_view>::type, std::string>);
static_assert(std::is_same_v<translate_wire<std::span<const int>>::type, std::vector<int>>);

consteval decorator_result nc(info f) { return native_consteval_as(f, ""); }
consteval decorator_result impl(info f) {
  return native_consteval_implementation_as(f, "");
}

namespace text {
  @nc consteval std::string_view name();       // expected-error@*:* {{the return type 'std::basic_string_view<char>' cannot be returned: std::meta::wire<std::basic_string_view<char>> has no from}}
  @impl int bad(std::string_view s) { return 0; }   // expected-error@*:* {{the parameter type 'std::basic_string_view<char>' cannot be read: std::meta::wire<std::basic_string_view<char>> has no from}}
}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile text.cppm -o text.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c text.pcm -o text.o
// RUN: %clangxx %{cxx-stdlib} -shared text.o -o libtext%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=text.pcm -fnative-macro-lib=./libtext%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note errors.cpp
