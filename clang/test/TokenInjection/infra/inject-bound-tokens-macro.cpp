// Value and entity tokens in the expansion of a raw-token macro call are
// materialized as in injected tokens (TokenInjectionParser::
// prepareInjectedTokens): an entity token of a type needs no typename, a value
// token used twice is two expressions.
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;

consteval seq decl(seq, seq name) {
  constexpr int v = 1;
  return ^^{ constexpr \(^^int) \(name) = \(std::meta::reflect_constant(v)) + \(std::meta::reflect_constant(v)); };
} consteval decl!(...) = decl;
decl!(x);
static_assert(x == 2);

struct S { int m; };
consteval seq size(seq, seq) { return ^^{ sizeof(\(^^S)) }; } consteval size!(...) = size;
static_assert(size!() == sizeof(int));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
