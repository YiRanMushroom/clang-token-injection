// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// extract<T>(r) of a variable or object is extract-value<T>(constant_of(r))
// ([meta.reflection.extract]): the value must be representable by
// reflect_constant (GCC g++.dg/reflect/crash24.C).

#include <meta>

struct NS {
  constexpr NS() {}
private:
  int x = 0;
};
constexpr NS ns;
constexpr NS x = std::meta::extract<NS>(^^ns); // expected-error {{values of non-structural type 'NS' cannot be represented as reflections}} expected-note {{in call to 'extract<NS>(}}

struct P {
  int a, b;
};
constexpr P p{1, 2};
static_assert(std::meta::extract<P>(^^p).b == 2);
static_assert(std::meta::extract<P>(std::meta::reflect_object(p)).a == 1);

constexpr int i = 42;
static_assert(std::meta::extract<int>(^^i) == 42);
static_assert(std::meta::extract<const int &>(^^i) == 42);

constexpr int arr[] = {1, 2, 3};
static_assert(std::meta::extract<const int *>(^^arr)[2] == 3);

// A pointer into a string literal is not a template argument, so
// reflect_constant cannot represent it; the reference path reads the variable.
constexpr const char *lit = "ab";
constexpr const char *e = std::meta::extract<const char *>(^^lit); // expected-error {{provided value cannot be represented by a reflection}} expected-note {{in call to 'extract<const char *>(^^lit)'}}
static_assert(std::meta::extract<const char *const &>(^^lit) == lit);
static_assert(std::meta::extract<const char *const &>(^^lit)[1] == 'b');
consteval int local() {
  constexpr int y = 3;
  return std::meta::extract<int>(^^y);
}
static_assert(local() == 3);
