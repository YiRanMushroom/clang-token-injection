// Converted from gcc/testsuite/g++.dg/decorators/void-order.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -fdecorator-eager-instantiation %s -o %t
// RUN: %t | FileCheck %s
// Instantiation order for void decorators: a specialization of a class template with a void decorator after the template-head is completed (its decorators run) wherever it is named as a type itself, e.g. as a template argument, so std::hash<Box<long>> sees the injected explicit specialization even when Box<long> was not instantiated before

#include <meta>
#include <functional>
#include <unordered_set>
#include <utility>
#include <cstdio>

template <class T> constexpr int seen = 0;
template <class T> int tag() { return 0; }

consteval void hashable_fin(std::meta::info cls) {
  std::meta::queue_injection(^^{
    template <> struct std::hash<\(cls)> {
      std::size_t operator()(const \(cls)& b) const { return std::hash<int>{}(b.v) + 1; }
    };
    template <> constexpr int seen<\(cls)> = 1;
    template <> int tag<\(cls)>() { return 7; }
  });
}
consteval std::meta::decorator_result hashable(std::meta::info) { return std::meta::on_finalize(^^hashable_fin); }
template <class T> @hashable struct Box {
  T v;
  bool operator==(const Box&) const = default;
};

// The t16 repro: (a) completed first, (b) hash named before Box<long> is
// instantiated, (c) inside a function template's instantiation.
std::size_t a() { Box<int> b{1}; return std::hash<Box<int>>{}(b); }
std::size_t b() { return std::hash<Box<long>>{}(Box<long>{1}); }
template <class T> std::size_t c(T x) { Box<T> bx{x}; return std::hash<Box<T>>{}(bx); }
std::size_t cc = c<short>(2);

// Pointer-keyed: std::hash<Ref<long>*> is injected; the set (whose Hash is
// std::hash<Ref<long>*>) is the first use and gets it.
consteval void ptr_hashable_fin(std::meta::info cls) {
  std::meta::queue_injection(^^{
    template <> struct std::hash<\(cls)*> {
      std::size_t operator()(const \(cls)* p) const { return std::size_t(p->v) + 100; }
    };
  });
}
consteval std::meta::decorator_result ptr_hashable(std::meta::info) { return std::meta::on_finalize(^^ptr_hashable_fin); }
template <class T> @ptr_hashable struct Ref { T v; };
std::unordered_set<Ref<long>*> rs;

// Only named in a type-id first (the set's default Hash argument is
// std::hash<Box<unsigned>>), then used.
std::unordered_set<Box<unsigned>> s;

// Nested: pair<Box<char>*, int> completes Box<char>.
using P = std::pair<Box<char>*, int>;
// Variable and function template specializations injected by the decorator
// are used, not the primaries.
static_assert(seen<Box<char>> == 1);
static_assert(seen<Box<signed char>> == 1);
int t() { return tag<Box<unsigned char>>(); }

int main() {
  s.insert(Box<unsigned>{5});
  s.insert(Box<unsigned>{5});
  Ref<long> r{7};
  rs.insert(&r);
  std::printf("%zu %zu\n", rs.hash_function()(&r), rs.size());
  if (rs.hash_function()(&r) != 107 || rs.size() != 1)
    __builtin_abort();
  std::printf("%zu %zu %zu %zu %zu %d\n", a(), b(), cc, s.size(),
              std::hash<Box<unsigned>>{}(Box<unsigned>{5}), t());
  if (a() != 2 || b() != 2 || cc != 3 || s.size() != 1
      || std::hash<Box<unsigned>>{}(Box<unsigned>{5}) != 6 || t() != 7)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: 107 1
2 2 3 1 6 7
