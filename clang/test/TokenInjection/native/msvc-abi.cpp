// Native code built for the Microsoft ABI (x86_64-pc-windows-msvc, release DLL
// runtime /MD), loaded by the compiler: the native target comes from the
// module file. Values and exceptions cross as in exceptions.cpp
// (recon/spec/behavior.md 4.3): an exception whose type crosses is thrown at
// the call; std::runtime_error, which does not cross, is an error of the
// compiler; an exception thrown and caught inside the native function does not
// leave it. An MSVC DLL exports only what it names: chk.def names the native
// functions (their Microsoft-mangled names). The RUN lines are of the forms
// clang/utils/token-injection/win/smoke-win.ps1 understands.

// REQUIRES: system-windows, msvc-native
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang --target=x86_64-pc-windows-msvc -fms-runtime-lib=dll -std=c++26 \
// RUN:   -freflection -ftoken-injection -fdecorators --precompile chk.cppm -o chk.pcm
// RUN: %clang --target=x86_64-pc-windows-msvc -fms-runtime-lib=dll -std=c++26 \
// RUN:   -freflection -ftoken-injection -fdecorators -c chk.pcm -o chk.obj
// RUN: %clang --target=x86_64-pc-windows-msvc -fms-runtime-lib=dll -shared chk.obj \
// RUN:   -Wl,/def:chk.def -o chk.dll
// RUN: %clang -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=chk.pcm -fnative-macro-lib=./chk.dll \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp

//--- chk.def
EXPORTS
  ?check@chk@@YAHV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@@Z
  ?derived@chk@@YAHH@Z
  ?fails@chk@@YAHH@Z
  ?inside@chk@@YAHH@Z
  ?parse@chk@@YA?AV?$expected@NV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@@std@@V?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@3@@Z

//--- types.hpp
#include <meta>
#include <expected>
#include <string>

consteval std::meta::decorator_result w(std::meta::info c) {
  return std::meta::wire_as(c, "");
}

namespace chk {
@w struct bad_input {
  std::string what;
  int at;
};
} // namespace chk

//--- chk.cppm
module;
#include "types.hpp"
#include <stdexcept>
export module chk;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

struct worse : chk::bad_input {};

export namespace chk {
@impl std::expected<double, std::string> parse(std::string s) {
  if (s.empty())
    return std::unexpected("empty");
  return std::stod(s);
}
@impl int check(std::string s) {
  if (s.size() > 3)
    throw bad_input{s, 3};
  return int(s.size());
}
@impl int fails(int) { throw std::runtime_error("no"); }
@impl int derived(int) { throw worse{{"d", 0}}; }
@impl int inside(int x) {
  try {
    throw std::runtime_error("inside");
  } catch (const std::exception &e) {
    return x + int(std::string(e.what()).size());
  }
}
} // namespace chk

//--- main.cpp
#include "types.hpp"

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace chk {
@nc consteval std::expected<double, std::string> parse(std::string);
@nc consteval int check(std::string);
@nc consteval int fails(int);
@nc consteval int derived(int);
@nc consteval int inside(int);
} // namespace chk

static_assert(chk::parse("2.5").value() == 2.5);
static_assert(chk::parse("").error() == "empty");

consteval int checked(std::string s) {
  try {
    return chk::check(s);
  } catch (const chk::bad_input &e) {
    return e.at * 100 + int(e.what.size());
  }
}
static_assert(checked("abc") == 3);
static_assert(checked("abcdef") == 306);

static_assert(chk::inside(1) == 7);

consteval int handled(int x) {
  try {
    return chk::fails(x); // expected-error {{an exception that cannot cross left the native function 'chk::fails'}}
  } catch (...) {
    return -1;
  }
}
static_assert(handled(1) == -1); // expected-error {{not an integral constant expression}}

static_assert(chk::derived(1) == 0); // expected-error {{not an integral constant expression}} \
  // expected-error {{an exception that cannot cross left the native function 'chk::derived'}}

// expected-note@*:* 0+ {{}}
// The same with -fexperimental-macro-support: a known failure, off until FIX-P-MSVC-XSTRING
// is fixed (with the option, the MSVC STL's <string> does not compile).
// OFF: mkdir -p %t.d && cd %t.d/../..
// OFF: rm -rf %t && split-file %s %t && cd %t
// OFF: %clang --target=x86_64-pc-windows-msvc -fms-runtime-lib=dll -std=c++26 \
// OFF:   -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile chk.cppm -o chk.pcm
// OFF: %clang --target=x86_64-pc-windows-msvc -fms-runtime-lib=dll -std=c++26 \
// OFF:   -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -c chk.pcm -o chk.obj
// OFF: %clang --target=x86_64-pc-windows-msvc -fms-runtime-lib=dll -shared chk.obj \
// OFF:   -Wl,/def:chk.def -o chk.dll
// OFF: %clang -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// OFF:   -fnative-module-file=chk.pcm -fnative-macro-lib=./chk.dll \
// OFF:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
