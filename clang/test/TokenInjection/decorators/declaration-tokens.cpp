// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// std::meta::declaration_tokens_of(info) (T7-DECLTOKENS): the declaration of
// a decorated entity as written after its decorators. While the decorators
// run, what has been parsed (a class through its '}', a function or variable
// through its declarator); after the declaration, all of it. It needs no
// -ftoken-reflections. Throws for an entity that was not decorated (GCC
// IMPLEMENTATION_NOTES "Declaration tokens").

#include <meta>

using namespace std::meta;

consteval void expect(info p, token_sequence want) {
  if (!(declaration_tokens_of(p) == want))
    throw "declaration_tokens_of differs";
}

struct B0 { };

// A class: through its '}' while the decorators run.
consteval decorator_result cls(info p) {
  expect(p, ^^{ struct S : private B0 { int x = 1; } });
  return keep();
}
@cls struct S : private B0 { int x = 1; };
static_assert(declaration_tokens_of(^^S) ==
              ^^{ struct S : private B0 { int x = 1; }; });

// A function definition: through its declarator, before the body.
consteval decorator_result fn_def(info p) {
  expect(p, ^^{ int f(int a, int b = 2) });
  return keep();
}
@fn_def int f(int a, int b = 2) { return a + b; }
static_assert(declaration_tokens_of(^^f) ==
              ^^{ int f(int a, int b = 2) { return a + b; } });

// A function declaration: through its declarator, before the ';'.
consteval decorator_result fn_decl(info p) {
  expect(p, ^^{ int g(int) });
  return keep();
}
@fn_decl int g(int);
static_assert(declaration_tokens_of(^^g) == ^^{ int g(int); });

// Attributes after the decorators are part of the declaration.
consteval decorator_result attr(info p) {
  expect(p, ^^{ [[nodiscard]] int h() });
  return keep();
}
@attr [[nodiscard]] int h();
static_assert(declaration_tokens_of(^^h) == ^^{ [[nodiscard]] int h(); });

// Variables: through the declarator, before the initializer.
consteval decorator_result var_init(info p) {
  expect(p, ^^{ int v });
  return keep();
}
@var_init int v = 3 + 4;
static_assert(declaration_tokens_of(^^v) == ^^{ int v = 3 + 4; });

consteval decorator_result var_plain(info p) {
  expect(p, ^^{ int w });
  return keep();
}
@var_plain int w;
static_assert(declaration_tokens_of(^^w) == ^^{ int w; });

// An alias-declaration: the decorators run after it.
consteval decorator_result alias(info p) {
  expect(p, ^^{ using Alias = const int*; });
  return keep();
}
@alias using Alias = const int*;
static_assert(declaration_tokens_of(^^Alias) ==
              ^^{ using Alias = const int*; });

// A member function declaration.
consteval decorator_result member(info p) {
  expect(p, ^^{ int m(int) const });
  return keep();
}
struct H {
  @member int m(int) const;
};
static_assert(declaration_tokens_of(^^H::m) == ^^{ int m(int) const; });

// Not decorated: throws.
struct Plain { };
consteval bool throws(info r) {
  try {
    declaration_tokens_of(r);
  } catch (std::meta::exception &) {
    return true;
  }
  return false;
}
static_assert(throws(^^Plain) && throws(^^int) && throws(^^throws));
static_assert(!throws(^^S) && !throws(^^f) && !throws(^^Alias));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -fdecorators -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify %s
