// recon/spec/behavior.md 4.3, Templates: the template arguments are passed
// along, all of them, the deduced ones too; the native specialization is
// instantiated in the generated translation unit when it is first needed.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile num.cppm -o num.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c num.pcm -o num.o
// RUN: %clangxx %{cxx-stdlib} -shared num.o -o libnum%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=num.pcm -fnative-macro-lib=./libnum%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp

//--- num.cppm
module;
#include <meta>
#include <string>
#include <vector>
#include <sstream>
export module num;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

export namespace num {
@impl template <class T, int N> double norm(std::vector<T> v, int k) {
  double s = 0;
  for (T x : v)
    s += double(x) * double(x);
  return s * N / k;
}

@impl template <class... Args> std::string const_fmt(std::string fmt, Args... args) {
  std::ostringstream os;
  size_t at = 0;
  auto one = [&](auto a) {
    size_t p = fmt.find("{}", at);
    os << fmt.substr(at, p - at) << a;
    at = p + 2;
  };
  (one(args), ...);
  os << fmt.substr(at);
  return os.str();
}

template <class T> T only_int(T t) requires (sizeof(T) == 4) { return t; }
@impl template <class T> T ident(T t) { return only_int(t); }
} // namespace num

//--- main.cpp
#include <meta>
#include <string>
#include <vector>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace num {
@nc template <class T, int N> consteval double norm(std::vector<T> v, int k);
@nc template <class... Args> consteval std::string const_fmt(std::string fmt, Args... args);
@nc template <class T> consteval T ident(T t);
} // namespace num

static_assert(num::norm<double, 3>({3.0, 4.0}, 3) == 25.0);
static_assert(num::norm<int, 2>({1, 2}, 1) == 10.0);
static_assert(num::const_fmt("{} {}", 1, 2.5) == "1 2.5");
static_assert(num::const_fmt("none") == "none");
static_assert(num::ident(7) == 7);

// Instantiating the native specialization fails: its errors are those of the
// call.
static_assert(num::ident(7LL) == 7); // expected-error {{not an integral constant expression}} \
  // expected-error {{does not compile}} \
  // expected-note {{only_int}}

// "the native call of 'f' failed", with the error.
// expected-note@*:* 0+ {{}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile num.cppm -o num.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c num.pcm -o num.o
// RUN: %clangxx %{cxx-stdlib} -shared num.o -o libnum%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=num.pcm -fnative-macro-lib=./libnum%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
