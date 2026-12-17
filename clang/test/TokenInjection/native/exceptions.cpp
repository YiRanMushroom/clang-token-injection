// recon/spec/behavior.md 4.3, Failing on purpose: an exception that leaves a
// native function crosses only if its type does; then it is thrown at the
// call, as the type known under the same name. Otherwise the call is an
// error, which no handler can catch.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile chk.cppm -o chk.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c chk.pcm -o chk.o
// RUN: %clangxx %{cxx-stdlib} -shared chk.o -o libchk%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=chk.pcm -fnative-macro-lib=./libchk%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp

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
@impl std::expected<double, int> parse(std::string s) {
  if (s.empty())
    return std::unexpected(1);
  return std::stod(s);
}
@impl int check(std::string s) {
  if (s.size() > 3)
    throw bad_input{s, 3};
  return int(s.size());
}
@impl int code(int x) {
  if (x < 0)
    throw x;
  return x;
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
@nc consteval std::expected<double, int> parse(std::string);
@nc consteval int check(std::string);
@nc consteval int code(int);
@nc consteval int fails(int);
@nc consteval int derived(int);
@nc consteval int inside(int);
} // namespace chk

// The usual way: std::expected.
static_assert(chk::parse("2.5").value() == 2.5);
static_assert(chk::parse("").error() == 1);

// An exception whose type crosses is thrown at the call.
consteval int checked(std::string s) {
  try {
    return chk::check(s);
  } catch (const chk::bad_input &e) {
    return e.at * 100 + int(e.what.size());
  }
}
static_assert(checked("abc") == 3);
static_assert(checked("abcdef") == 306);

consteval int coded(int x) {
  try {
    return chk::code(x);
  } catch (int e) {
    return e * 10;
  }
}
static_assert(coded(4) == 4);
static_assert(coded(-4) == -40);

// Thrown and caught inside the native function: nothing crosses.
static_assert(chk::inside(1) == 7);

// Not caught: as for any exception in constant evaluation.
static_assert(chk::check("long one") == 0); // expected-error {{not an integral constant expression}}

// The type does not cross: an error of the compiler, not an exception.
consteval int handled(int x) {
  try {
    return chk::fails(x); // expected-error {{an exception that cannot cross left the native function 'chk::fails'}}
  } catch (...) {
    return -1;
  }
}
static_assert(handled(1) == -1); // expected-error {{not an integral constant expression}}

// Only the type itself crosses, not a base of it.
static_assert(chk::derived(1) == 0); // expected-error {{not an integral constant expression}} \
  // expected-error {{an exception that cannot cross left the native function 'chk::derived'}}

// expected-note@*:* 0+ {{}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile chk.cppm -o chk.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c chk.pcm -o chk.o
// RUN: %clangxx %{cxx-stdlib} -shared chk.o -o libchk%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=chk.pcm -fnative-macro-lib=./libchk%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
