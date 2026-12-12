// recon/spec/behavior.md 12.2, example 1: a decorator after the head runs when the specialization is instantiated.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <cstddef>
#include <meta>
#include <type_traits>
using namespace std::meta;

consteval decorator_result hf(info c) {
  return add_members(^^{ friend std::size_t hash(const \(c)&) { return 0; } });
}
template <class T> @hf struct H { };

H<int> h;                            // hf(^^H<int>) ran when H<int> was instantiated

static_assert(std::is_same_v<decltype(hash(h)), std::size_t>);
static_assert(std::is_same_v<decltype(hash(H<int>())), std::size_t>);
std::size_t use = hash(h);
