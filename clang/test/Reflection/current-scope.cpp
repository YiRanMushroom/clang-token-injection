// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// std::meta::current_function, current_class and current_namespace (P3795):
// the scope of access_context::current(), as the GCC fork
// (g++.dg/reflect/current_*.C).

#include <meta>

using namespace std::meta;

consteval info foo(info x = current_function()) {
  static_assert(current_function() == ^^foo);
  return x;
}
static_assert(foo(^^int) == ^^int);

void qux() { static_assert(foo() == ^^qux); }

struct T {
  info t = current_function();
};

void bar() {
  static_assert(current_function() == ^^bar);
  static_assert(foo() == ^^bar);
  static_assert(T{}.t == ^^bar);
  static_assert(is_constructor(T().t) && parent_of(T().t) == ^^T);
  // A consteval block is not a scope of its own.
  consteval {
    static_assert(current_function() == ^^bar);
    consteval { static_assert(current_function() == ^^bar); }
  }
  auto l = []() {
    int v = 0;
    static_assert(current_function() == parent_of(^^v));
    static_assert(parent_of(parent_of(current_function())) == ^^bar);
  };
}

// The initializer and the immediate invocation are diagnosed each.
constexpr info a = current_function(); // expected-error {{constexpr variable 'a' must be initialized by a constant expression}} \
                                       // expected-error {{call to consteval function 'std::meta::current_function' is not a constant expression}}
// expected-note@__meta/scope.h:* 2 {{uncaught exception of type 'std::meta::exception': 'current scope does not represent a function'}}

struct C {
  void f() { static_assert(current_class() == ^^C); }
  static_assert(current_class() == ^^C);
  info c = current_class();
};
void cls() {
  static_assert(C().c == ^^C); // the constructor of C
  auto l = []() {
    int v = 0;
    static_assert(current_class() == parent_of(parent_of(^^v)));
  };
}
void nocls() {
  constexpr info c = current_class(); // expected-error {{constexpr variable 'c' must be initialized by a constant expression}} \
                                      // expected-error {{call to consteval function 'std::meta::current_class' is not a constant expression}}
  // expected-note@__meta/scope.h:* 2 {{uncaught exception of type 'std::meta::exception': 'current scope does not represent a class nor a member function'}}
}

static_assert(current_namespace() == ^^::);
namespace N {
static_assert(current_namespace() == ^^N);
namespace M {
static_assert(current_namespace() == ^^M);
consteval { static_assert(current_namespace() == ^^M); }
struct S {
  void f() { static_assert(current_namespace() == ^^M); }
};
} // namespace M
} // namespace N

// access_context::current() skips consteval blocks as well.
void ctx() {
  consteval { static_assert(access_context::current().scope() == ^^ctx); }
}
