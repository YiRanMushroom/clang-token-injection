// Converted from gcc/testsuite/g++.dg/decorators/declaration-tokens.C by dg2lit.py
// REQUIRES: cxx-stdlib
// XFAIL: *
// clang: needs on_finalize (record_fin; T4-ADD).
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// X2 decorators — std::meta::declaration_tokens_of(info): the tokens of a decorated entity's declaration as written after its decorators.  While the decorators run, what has been parsed: a class through its closing brace, a function through its declarator, a variable through its declarator (its decorators run before the initializer, set_body branch); once the declaration is parsed (on_finalize), all of it (class-head and body with the declarators and the `;`, a function declaration or definition, an alias-declaration).  It throws for an entity that was not decorated.

#include <meta>

using namespace std::meta;

// Records the tokens seen by the decorator (NAME_now) and by on_finalize
// (NAME_text) as strings.
consteval void record_fin(info p) {
  queue_injection(^^{
    constexpr const char* \(id(identifier_of(p), "_text")) = \(display_string_of(declaration_tokens_of(p)));
  });
}
consteval decorator_result record(info p) {
  return define_outside(^^{
    constexpr const char* \(id(identifier_of(p), "_now")) = \(display_string_of(declaration_tokens_of(p)));
  }).with_next(on_finalize(^^record_fin));
}

constexpr bool same(const char* a, const char* b) {
  while (*a and *a == *b) { ++a; ++b; }
  return *a == *b;
}

struct B0 { };
@record struct S : private B0 { int x = 1; } s_obj;
static_assert(same(S_now, "struct S : private B0 { int x = 1; }"));
static_assert(same(S_text, "struct S : private B0 { int x = 1; } s_obj;"));

@record int f(int a, int b = 2) { return a + b; }
static_assert(same(f_now, "int f(int a, int b = 2)"));
static_assert(same(f_text, "int f(int a, int b = 2) { return a + b; }"));

@record int g(int);
static_assert(same(g_now, "int g(int)"));
static_assert(same(g_text, "int g(int);"));

@record int v = 3 + 4;
static_assert(same(v_now, "int v"));
static_assert(same(v_text, "int v = 3 + 4;"));

@record using Alias = const int*;
static_assert(same(Alias_now, "using Alias = const int*;"));
static_assert(same(Alias_text, "using Alias = const int*;"));

// Not decorated: throws.
struct Plain { };
consteval bool throws(info r) {
  try { declaration_tokens_of(r); } catch (std::meta::exception&) { return true; }
  return false;
}
static_assert(throws(^^Plain) and throws(^^int) and throws(^^throws));
static_assert(not throws(^^S) and not throws(^^f));
