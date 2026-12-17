// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Cases that crashed (found with clangd).
#include <meta>
#include <array>
using namespace std::meta;

// (1) An anonymous union added to a complete class is rejected; the union
// itself is complete and is only removed.
consteval void add_union(info c) { queue_injection(c, ^^{ union { int u; }; }); }   // expected-error {{cannot add a non-static data member to the complete class 'C1'}}
consteval decorator_result fin(info) { return on_finalize(^^add_union); }
@fin struct C1 { int a; };
static_assert(sizeof(C1) == sizeof(int));

// (2) A decorator replaces a static data member that has an initializer:
// the initializer, already taken, is not parsed again.
consteval decorator_result widen(info m) {
  return replace(^^{ static inline long \(id(identifier_of(m))) = 3; });
}
struct V { @widen static inline int y = 3; };
static_assert(__is_same(decltype(V::y), long));

// (3) The helper expression of an iterating expansion statement is lexed
// from a string; its tokens are not tokens of the translation unit, so the
// function body as written is unchanged.
constexpr std::array<int, 2> arr{1, 2};
consteval int sum() { int s = 0; template for (constexpr int x : arr) s += x; return s; }
static_assert(sum() == 3);
static_assert(body_tokens_of(function_body_of(^^sum)) ==
              ^^{ { int s = 0; template for (constexpr int x : arr) s += x; return s; } });
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
