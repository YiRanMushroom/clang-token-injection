// recon/spec/behavior.md 12.3, example 2: a specialization formed only to try something runs the hook too.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <cstddef>
#include <functional>
#include <meta>
#include <type_traits>
using namespace std::meta;

// 12.3, example 1
consteval void mk_hash(info spec) {
  // injects:  template <> struct std::hash<spec> { ... };
  queue_injection(^^std, ^^{
    template <> struct hash<\(spec)> {
      size_t operator()(const \(spec)&) const noexcept { return 0; }
    };
  });
}
consteval decorator_result hashable(info) { return on_substitution(^^mk_hash); }

@hashable template <class T> struct Box { T v; };

template <class T> auto h(T t) -> decltype(std::hash<Box<T>>{}(Box<T>{t}));
void h(...);
auto x = h(1L);                      // the first h is chosen: the hook ran while the candidate was examined

static_assert(std::is_same_v<decltype(x), std::size_t>);
static_assert(std::is_same_v<decltype(h(1L)), std::size_t>);
