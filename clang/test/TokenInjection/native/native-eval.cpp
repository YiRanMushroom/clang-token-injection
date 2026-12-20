// recon/spec/behavior.md 4.5: @gtl::native_eval (<gtl/native>) on a function
// of a module with both versions writes both declarations: in the native
// version the function as written, marked native_consteval_implementation;
// in the target version a consteval function of the same name and type,
// declared native_consteval, whose calls run the native one. export need
// not be written: the native version is always exported, the target version
// unless native_eval({.export_from_target = false}) says otherwise.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// The native version, built into a native library.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile upper.cppm -o upper-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c upper-native.pcm -o upper-native.o
// RUN: %clangxx %{cxx-stdlib} -shared upper-native.o -o libupper%pluginext
// The target version.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile upper.cppm -o upper.pcm
// The program: the calls run natively.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fmodule-file=upper=upper.pcm -fnative-module-file=upper-native.pcm \
// RUN:   -fnative-macro-lib=./libupper%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// Native code that native-imports the module gets the ordinary functions.
// A native unit of upper: the ordinary functions.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -fgcpp-native-build -fmodule-file=upper=upper-native.pcm \
// RUN:   -fsyntax-only -Xclang -verify upper-impl.cpp
// Native code of another module: upper's target version, compiled for the
// native machine; the calls run natively, loading upper's native library.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -fgcpp-native-build -Xclang -ftarget-import-file=upper=upper.pcm \
// RUN:   -fnative-module-file=upper-native.pcm -fnative-macro-lib=./libupper%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify gen.cppm
// Only at namespace scope.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify member.cpp

//--- upper.cppm
native target module;
#include <meta>
#include <string>
#include <vector>
#include <gtl/native>
export target native module upper;
namespace txt {
@gtl::native_eval export std::string shout(std::string s) {
  for (char &c : s)
    if (c >= 'a' && c <= 'z')
      c -= 'a' - 'A';
  return s + "!";
}
@gtl::native_eval export template <class T>
requires (sizeof(T) >= 4)
constexpr T twice(T v) { return v + v; }
// A leading attribute-specifier-seq stays first: consteval follows it.
@gtl::native_eval export [[nodiscard]] [[maybe_unused]] int eight() { return 8; }
@gtl::native_eval export template <class T> [[nodiscard]] T same(T v) { return v; }
// Exported from both versions without export.
@gtl::native_eval std::string quiet(std::string s) { return "(" + s + ")"; }
// A helper of the module's own code: exported natively only.
@gtl::native_eval({.export_from_target = false})
std::string join_impl(std::string sep, auto... parts) {
  std::string r;
  ((r += (r.empty() ? "" : sep) + std::to_string(parts)), ...);
  return r;
}
// native::info and native::token_sequence are std::meta's in the target
// version.
@gtl::native_eval std::string name_of(std::meta::native::info r) {
  return std::meta::native::display_string_of(r);
}
@gtl::native_eval std::meta::native::token_sequence
twice_tokens(std::meta::native::token_sequence t) { return t + t; }
// Inside other types too: a std::vector<std::meta::info> parameter.
@gtl::native_eval std::meta::native::info
pick(std::vector<std::meta::native::info> rs, int i) { return rs[i]; }
export template <class... Args>
consteval std::string join(const char *sep, const Args &...args) {
  return join_impl(std::string(sep), args...);
}
}

//--- main.cpp
#include <string>
import upper;
static_assert(txt::shout("abc") == "ABC!");
static_assert(txt::twice(21) == 42);
static_assert(txt::twice(1.5) == 3.0);
static_assert(txt::quiet("q") == "(q)");
static_assert(txt::eight() == 8);
static_assert(txt::same(7) == 7);
static_assert(txt::join(", ", 1, 2, 3) == "1, 2, 3");
static_assert(txt::name_of(^^int) == "int");
static_assert(txt::twice_tokens(^^{ 1 }).size() == 2);
static_assert(txt::pick({^^int, ^^char}, 1) == ^^char);
static_assert(txt::join_impl(std::string("-"), 1) == "1"); // expected-error {{declaration of 'join_impl' must be imported from module 'upper' before it is required}} expected-note@upper.cppm:* {{declaration here is not visible}} expected-note@upper.cppm:* {{in token sequence injected here}}
std::string at_run_time() {
  return txt::shout("x"); // expected-error {{call to consteval function 'txt::shout' is not a constant expression}} expected-note {{pointer to subobject of temporary is not a constant expression}} expected-note {{temporary created here}}
}

//--- upper-impl.cpp
// expected-no-diagnostics
native module;
#include <string>
native module upper;
std::string g() { return txt::shout("x"); }
int h(int v) { return txt::twice(v); }
std::string q() { return txt::quiet("x") + txt::join_impl(std::string(","), 1, 2); }

//--- gen.cppm
native module;
#include <string>
export native module gen;
import upper;
static_assert(txt::shout("q") == "Q!");
std::string g() {
  return txt::shout("x"); // expected-error {{call to consteval function 'txt::shout' is not a constant expression}} expected-note {{pointer to subobject of temporary is not a constant expression}} expected-note {{temporary created here}}
}

//--- member.cpp
#include <gtl/native>
struct S {
  @gtl::native_eval int f() { return 1; } // expected-error {{decorator 'gtl::native_eval' requires a function at namespace scope}}
};
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile upper.cppm -o upper-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c upper-native.pcm -o upper-native.o
// RUN: %clangxx %{cxx-stdlib} -shared upper-native.o -o libupper%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile upper.cppm -o upper.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fmodule-file=upper=upper.pcm -fnative-module-file=upper-native.pcm \
// RUN:   -fnative-macro-lib=./libupper%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -Xclang -fgcpp-native-build -fmodule-file=upper=upper-native.pcm \
// RUN:   -fsyntax-only -Xclang -verify upper-impl.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -Xclang -fgcpp-native-build -Xclang -ftarget-import-file=upper=upper.pcm \
// RUN:   -fnative-module-file=upper-native.pcm -fnative-macro-lib=./libupper%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify gen.cppm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify member.cpp
