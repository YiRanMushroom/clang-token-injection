// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// std::meta::is_open (T4-SELF): whether an entity may still be changed by its
// own decorators. The cases of GCC's token-injection/remove-visibility.C that
// do not need replace or discard, and the entity of a running decorator.

#include <meta>
using namespace std::meta;

struct B { int x; };

struct D : B {
  int y;
  void fn();
  static_assert(is_open(^^D));
  static_assert(is_open(^^fn));
  struct In {
    static_assert(is_open(^^D) && is_open(^^In));
  };
};
static_assert(!is_open(^^D));
static_assert(!is_open(^^D::In));
static_assert(!is_open(^^B));
static_assert(!is_open(^^int));
static_assert(!is_open(^^D::fn));

void declared();
void defined() {}
void deleted() = delete;
static_assert(!is_open(^^declared));
static_assert(!is_open(^^defined));
static_assert(!is_open(^^deleted));

struct E {
  void body() {}
  // The body of a member function is parsed at the closing brace.
  static_assert(is_open(^^body));
};
static_assert(!is_open(^^E::body));

// The entity of a running decorator is open; afterwards it is not.
consteval decorator_result must_be_open(info r) {
  if (!is_open(r))
    throw "closed";
  return keep();
}
@must_be_open int f() { return 1; }
@must_be_open int v = 1;
@must_be_open struct S { @must_be_open int m = 2; @must_be_open void g() {} };
static_assert(!is_open(^^f) && !is_open(^^v) && !is_open(^^S::m));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -fdecorators -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify %s
