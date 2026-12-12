// recon/spec/behavior.md 7.3, example 3: `export` is not part of the decorated declaration: the
// decorator does not see it, and what replaces the declaration is exported.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
module;
#include <meta>
export module m;
using namespace std::meta;
using seq = token_sequence;

consteval decorator_result rep(info) { return replace(^^{ int g(); }); }
@rep export int g() { return 1; }        // g is exported
static_assert(is_exported(^^g));
static_assert(!has_definition(^^g));     // the replacement `int g();` is what was declared

consteval decorator_result make_inline(seq d) { return replace(^^{ inline \(d) }); }
@make_inline export int c = 0;           // make_inline receives  int c = 0;  c is exported
static_assert(is_exported(^^c));
static_assert(is_inline(^^c) && type_of(^^c) == ^^int);

// What a decorator of this form receives, shown by one that compares it (make_inline itself does
// not show its argument).
consteval decorator_result make_inline2(seq d) {
  if (d != ^^{ int c2 = 0; })
    throw 1;
  return replace(^^{ inline \(d) });
}
@make_inline2 export int c2 = 0;
static_assert(is_exported(^^c2) && is_inline(^^c2));
