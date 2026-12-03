// Converted from gcc/testsuite/g++.dg/decorators/exit-void-order-annotate.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// exit-void-order.C without -fdecorator-eager-instantiation: the per-instantiation decorator only annotates its class; one constrained partial specialization of members<T> reads the annotation; members<Box<char>> completes Box<char> through the annotations_of in the constraint (query-driven), so it is "v w" too

#include <meta>
#include <string>
#include <cstring>
#include <cstdio>

struct describe_tag { };

consteval bool described(std::meta::info r) {
  return !annotations_of_with_type(r, ^^describe_tag).empty();
}
consteval const char* names_of(std::meta::info cls) {
  std::string names;
  for (auto m : nonstatic_data_members_of(cls, std::meta::access_context::unchecked()))
    names += std::string(names.empty() ? "" : " ") + std::string(identifier_of(m));
  return std::define_static_string(names);
}

template <class T> constexpr const char* members = "";
template <class T> requires (described(^^T))
constexpr const char* members<T> = names_of(^^T);

consteval void describe_fin(std::meta::info cls) {
  std::meta::annotate(cls, std::meta::reflect_constant(describe_tag{}));
}
consteval std::meta::decorator_result describe(std::meta::info) { return std::meta::on_finalize(^^describe_fin); }

template <class T>
@describe struct Box { T v; T w; };

int main() {
  Box<int> bi{1, 2};
  std::printf("%s; %s; [%s]\n", members<Box<int>>, members<Box<char>>, members<int>);
  if (std::strcmp(members<Box<int>>, "v w") || std::strcmp(members<Box<char>>, "v w")
      || std::strcmp(members<int>, "") || bi.v + bi.w != 3)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: v w; v w; []
