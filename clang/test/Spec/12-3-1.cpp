// recon/spec/behavior.md 12.3, example 1: on_substitution runs when a specialization is first formed, without instantiating it.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <cstddef>
#include <functional>
#include <meta>
#include <type_traits>
#include <unordered_set>
using namespace std::meta;

consteval void mk_hash(info spec) {
  // injects:  template <> struct std::hash<spec> { ... };
  queue_injection(^^std, ^^{
    template <> struct hash<\(spec)> {
      size_t operator()(const \(spec)&) const noexcept { return 0; }
    };
  });
  // and, to make the moment visible without naming the specialization again:  constexpr bool hashed_<argument> = true;
  queue_injection(^^{ constexpr bool \(id("hashed_", display_string_of(template_arguments_of(spec)[0]))) = true; });
}
consteval decorator_result hashable(info) { return on_substitution(^^mk_hash); }

@hashable template <class T> struct Box { T v; };

Box<long>* p;                        // mk_hash(^^Box<long>) runs here; Box<long> is not instantiated
static_assert(hashed_long);
std::unordered_set<Box<int>> s;      // mk_hash(^^Box<int>) runs when Box<int> is formed,
                                     //   before std::hash<Box<int>> is looked at
static_assert(hashed_int);

static_assert(std::is_default_constructible_v<std::hash<Box<long>>>);
static_assert(std::is_default_constructible_v<std::hash<Box<int>>>);
static_assert(std::is_invocable_r_v<std::size_t, std::hash<Box<int>>, const Box<int>&>);
static_assert(!std::is_default_constructible_v<std::hash<std::unordered_set<int>>>);   // the primary template: disabled

// Box<long> is not instantiated: it can still be specialized explicitly.
template <> struct Box<long> { };
