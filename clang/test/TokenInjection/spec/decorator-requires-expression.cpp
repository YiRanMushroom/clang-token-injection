// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// The braces of a requires-expression are not a function body: the tokens
// of a declaration end after the body (spec 11.4, 13.2; review D7).

#include <meta>
using namespace std::meta;

consteval decorator_result two_decls(info) {
  return replace(^^{
    template <class T> int g(T t) requires requires { t.x; } { return t.x + 1; }
    int after_g = 2;
  });
}
@two_decls template <class T> int g(T t) { return 0; }
struct X { int x = 4; };
int use_g = g(X{}) + after_g;

consteval decorator_result keep_tokens(token_sequence d) { return replace(d); }
@keep_tokens template <class T> int h(T t) requires requires (T u) { u.x; } && true { return t.x; }
int use_h = h(X{});
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
