// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// Spec 12.3 as written: on_substitution specializes std::hash before
// std::unordered_set looks at it.
#include <functional>
#include <meta>
#include <unordered_set>
using namespace std::meta;

consteval void mk_hash(info spec) {
  queue_injection(^^std, ^^{ template <> struct hash<\(spec)> {
    std::size_t operator()(const \(spec) &) const { return 1; } }; });
}
consteval decorator_result hashable(info) { return on_substitution(^^mk_hash); }

@hashable template <class T> struct Box { T v; bool operator==(const Box &) const = default; };

Box<long> *p;                        // mk_hash(^^Box<long>) runs here
std::unordered_set<Box<int>> s;      // mk_hash(^^Box<int>) runs when Box<int> is formed

template <class T> auto h(T t) -> decltype(std::hash<Box<T>>{}(Box<T>{t}));
void h(...);
auto x = h(1L);                      // the first h is chosen
static_assert(__is_same(decltype(x), std::size_t));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
