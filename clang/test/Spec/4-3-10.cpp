// recon/spec/behavior.md 4.3, example 10: failing on purpose. A native
// function that can fail returns std::expected; an exception crosses only if
// its type does.

// REQUIRES: cxx-stdlib, plugins
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fmodule-version=native -fnative-machine -c p.cppm -o p.n.o -fmodule-output=p.n.pcm
// RUN: %clangxx %{cxx-stdlib} -fnative-machine -shared p.n.o -o libp%pluginext
// RUN: %{cc} -fnative-module-file=p.n.pcm -fnative-macro-lib=./libp%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
//--- p.cppm
native module;
#include <meta>
#include <expected>
#include <stdexcept>
#include <string>
export native module p;
using namespace std::meta;
@wire export struct bad_input { std::string what; };
export {
@native_consteval_implementation std::expected<double, std::string> parse(std::string s) {
  if (s == "1.5") return 1.5;
  return std::unexpected("not a number: " + s);
}
@native_consteval_implementation int checked(int x) {
  if (x < 0) throw bad_input{"negative"};          // -> thrown at the call as bad_input, can be caught there
  if (x == 0) throw std::runtime_error("zero");    // -> error: an exception that cannot cross left the native function
  return x;
}
}

//--- main.cpp
#include <meta>
#include <expected>
#include <string>
using namespace std::meta;
// expected-note@*:* 0+ {{}}
@native_consteval consteval std::expected<double, std::string> parse(std::string);   // the usual way
static_assert(parse("1.5") == 1.5);
static_assert(parse("x").error() == "not a number: x");

@wire struct bad_input { std::string what; };
@native_consteval consteval int checked(int);
consteval int safe(int x) {
  try {
    return checked(x);           // expected-error {{an exception that cannot cross left the native function 'checked'}}
  } catch (const bad_input &b) { return b.what == "negative" ? -1 : -2; }
    catch (...) { return -3; }  // no handler can catch it
}
static_assert(safe(5) == 5);
static_assert(safe(-5) == -1);
constexpr int z = safe(0);       // expected-error {{must be initialized by a constant expression}}
