// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// type_of / return_type_of of a function with a placeholder return type
// deduce it from the definition, instantiating it if needed, as a use would
// (GCC g++.dg/reflect/type_of3.C).

#include <meta>

using namespace std::meta;

struct S {
  auto g() { return 0; }
};
int h() { return 0; }

template <class T> struct ST {
  auto g() { return T{}; }
  static auto s() { return T{}; }
};

static_assert(type_of(^^S::g) == type_of(^^h));
static_assert(type_of(^^ST<int>::g) == type_of(^^h));
static_assert(return_type_of(^^ST<long>::s) == ^^long);

template <class T> auto tf(T t) { return t; }
static_assert(type_of(^^tf<char>) == ^^char(char));

// Without a definition: the declared type, with its placeholder (3.3a).
auto undefined();
static_assert(is_placeholder(return_type_of(type_of(^^undefined))));
