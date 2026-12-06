// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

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

// Without a definition the function still has no type.
auto undefined();
static_assert(!is_type(type_of(^^undefined))); // expected-error {{static assertion expression is not an integral constant expression}} expected-note {{in call to 'type_of(}}
// expected-note@* {{uncaught exception}}
// expected-note@*:* 1 {{in call to '__throw_meta_exception(}}
