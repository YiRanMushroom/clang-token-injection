// recon/spec/behavior.md 4.3, errors at a call: no native code given, and
// std::meta::bad_wire leaving wire<T>::to or wire<T>::from on either side
// (it names the type whose wire threw). 4.2: gtl::implement_wire with a name.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note nocode.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile geo.cppm -o geo.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c geo.pcm -o geo.o
// RUN: %clangxx %{cxx-stdlib} -shared geo.o -o libgeo%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=geo.pcm -fnative-macro-lib=./libgeo%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify \
// RUN:   -Xclang -verify-ignore-unexpected=note main.cpp

//--- geo.hpp
#include <meta>
#include <gtl/wire>
using namespace std::meta;

namespace third { struct vec3 { int a, b, c; }; }
gtl::implement_wire<third::vec3>!(geo::vec3);   // also declares geo::vec3

// A type whose wire throws std::meta::bad_wire.
struct T { int v; };
template <> struct std::meta::wire<T> {
  static constexpr wire_data to(const T &t) {
    if (t.v < 0)
      throw bad_wire("negative");
    return wire_data(t.v);
  }
  static constexpr T from(const wire_data &d) {
    int x = d.as<int>();
    if (x > 100)
      throw bad_wire("too big");
    return {x};
  }
};

//--- geo.cppm
module;
#include "geo.hpp"
export module geo;
export using ::T;
export namespace third { using third::vec3; }
export namespace geo { using geo::vec3; }

export namespace app {
@native_consteval_implementation int id(T t) { return t.v; }
@native_consteval_implementation T mk(int x) { return {x}; }
@native_consteval_implementation int s3(geo::vec3 v) { return v.a + v.b + v.c; }
} // namespace app

//--- main.cpp
#include "geo.hpp"

namespace app {
@native_consteval consteval int id(T);
@native_consteval consteval T mk(int);
@native_consteval consteval int s3(geo::vec3);
} // namespace app

static_assert(std::is_same_v<geo::vec3, third::vec3>);
static_assert(app::s3({1, 2, 3}) == 6);   // matched under the name geo::vec3
static_assert(app::id(T{5}) == 5);
static_assert(app::mk(7).v == 7);

// On the compiler's side: an exception of the evaluation, at the call.
static_assert(app::id(T{-1}) == 0); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{uncaught exception of type 'bad_wire': 'std::meta::bad_wire left std::meta::wire<T>::to: negative'}}
static_assert(app::mk(200).v == 0); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{uncaught exception of type 'bad_wire': 'std::meta::bad_wire left std::meta::wire<T>::from: too big'}}

// Like any exception, it can be caught.
consteval int caught(int v) {
  try {
    return app::id(T{v});
  } catch (const bad_wire &) {
    return -1;
  }
}
static_assert(caught(-3) == -1);

// In the native code: an error at the call.
static_assert(app::id(T{200}) == 0); // expected-error {{not an integral constant expression}} \
  // expected-error {{std::meta::bad_wire left std::meta::wire<T>::from in the native code: too big}}

//--- nocode.cpp
#include <meta>
using namespace std::meta;
@native_consteval consteval int twice(int);
static_assert(twice(1) == 2); // expected-error {{not an integral constant expression}} \
  // expected-error {{no native code was given on the command line (-fnative-module-file=, -fnative-macro-lib=) for the native function 'twice'}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note nocode.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile geo.cppm -o geo.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c geo.pcm -o geo.o
// RUN: %clangxx %{cxx-stdlib} -shared geo.o -o libgeo%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=geo.pcm -fnative-macro-lib=./libgeo%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify \
// RUN:   -Xclang -verify-ignore-unexpected=note main.cpp
