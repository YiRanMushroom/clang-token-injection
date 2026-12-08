// recon/spec/behavior.md 4.5: @gtl::native_eval (<gtl/native>) on a function
// of a module with both versions. Importers of the native version see a
// consteval function whose calls run the function of the native build; in
// the target version the function is as written.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-sources=sources.txt -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// The target version, at run time.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile upper.cppm -o upper.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fmodule-file=upper=upper.pcm -fsyntax-only -Xclang -verify other.cpp
// Only at namespace scope.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify member.cpp

//--- sources.txt
upper.cppm

//--- upper.cppm
native target module;
#include <meta>
#include <string>
#include <gtl/native>
export target native module upper;
namespace txt {
@gtl::native_eval export std::string shout(std::string s) {
#ifdef __GCPP_NATIVE__
  for (char &c : s)
    if (c >= 'a' && c <= 'z')
      c -= 'a' - 'A';
  return s + "!";
#else
  return "target";
#endif
}
@gtl::native_eval export template <class T>
requires (sizeof(T) >= 4)
constexpr T twice(T v) { return v + v; }
}

//--- main.cpp
// expected-no-diagnostics
#include <string>
native import upper;
static_assert(txt::shout("abc") == "ABC!");
static_assert(txt::twice(21) == 42);
static_assert(txt::twice(1.5) == 3.0);

//--- other.cpp
// expected-no-diagnostics
#include <string>
import upper;
std::string at_run_time() { return txt::shout("x"); }
constexpr int folded = txt::twice(2);
static_assert(folded == 4);

//--- member.cpp
#include <gtl/native>
struct S {
  @gtl::native_eval int f() { return 1; } // expected-error {{only a function or function template at namespace scope can be evaluated natively}}
};
