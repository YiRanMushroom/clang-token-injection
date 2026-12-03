// Converted from gcc/testsuite/g++.dg/decorators/annotate-template-id.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// ^^\(tmpl)<T> in injected tokens reflects the template-id (it was read as \(tmpl) < T >); here in a partial specialization injected by a decorator before the template-head

#include <meta>
#include <functional>
#include <unordered_set>
#include <cstdio>

consteval void hashable_fin(std::meta::info tmpl) {
  std::meta::queue_injection(^^{
    template <class T> struct std::hash<\(tmpl)<T>> {
      std::size_t operator()(const \(tmpl)<T>& x) const {
        std::size_t h = 0;
        template for (constexpr auto m :
                      std::define_static_array(std::meta::nonstatic_data_members_of(
                          ^^\(tmpl)<T>, std::meta::access_context::unchecked())))
          h = h * 31 + std::hash<std::remove_cvref_t<decltype(x.[:m:])>>{}(x.[:m:]) + 1;
        return h;
      }
    };
  });
}
consteval std::meta::decorator_result hashable(std::meta::info) { return std::meta::on_finalize(^^hashable_fin); }

@hashable template <class T> struct Box { T v; int w; };

std::size_t b() { return std::hash<Box<long>>{}(Box<long>{1, 2}); }

int main() {
  std::unordered_set<Box<short>> s;
  std::printf("%zu %zu %zu\n", b(), std::hash<Box<short>>{}(Box<short>{1, 2}), s.size());
  if (b() != 65 || std::hash<Box<short>>{}(Box<short>{1, 2}) != 65)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: 65 65 0
