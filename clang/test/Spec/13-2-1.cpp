// recon/spec/behavior.md 13.2, example 1: a decorator with a token sequence parameter gets the tokens of the declaration and may replace them.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <type_traits>
using namespace std::meta;
using seq = token_sequence;

consteval decorator_result make_static(seq decl) {
  // decl is `int counter = 0;` : tokens, not yet a declaration
  if (decl != ^^{ int counter = 0; })
    throw 1;
  return replace(^^{ static inline \(decl) });
}

struct S {
  @make_static int counter = 0;      // the compiler parses:  static inline int counter = 0;
};

static_assert(is_variable(^^S::counter) && is_static_member(^^S::counter) && is_inline(^^S::counter));
static_assert(std::is_same_v<decltype(&S::counter), int*>);
static_assert(nonstatic_data_members_of(^^S, access_context::unchecked()).size() == 0);
static_assert(__is_empty(S));
