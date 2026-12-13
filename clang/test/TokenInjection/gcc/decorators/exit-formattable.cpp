// Converted from gcc/testsuite/g++.dg/decorators/exit-formattable.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// X2 decorators round 2 exit — void decorators: @formattable and @hashable return void, replace nothing, run on the complete real class and inject std::formatter / std::hash specializations into the global namespace (qualified names)

#include <meta>
#include <gtl/tokens>
#include <format>
#include <string>
#include <unordered_set>
#include <cstdio>

consteval void formattable_fin(std::meta::info cls) {
  std::string fmt = std::string(identifier_of(cls)) + "{{";
  auto args = gtl::list_builder(^^{ , });
  bool first = true;
  for (auto m : nonstatic_data_members_of(cls, std::meta::access_context::unchecked())) {
    fmt += (first ? "" : ", ") + std::string(identifier_of(m)) + "={}";
    first = false;
    args += ^^{ v.\(std::meta::id(identifier_of(m))) };
  }
  fmt += "}}";
  std::meta::queue_injection(^^::, ^^{
    template <>
    struct std::formatter<\(cls)> : std::formatter<std::string_view> {
      auto format(const \(cls)& v, std::format_context& ctx) const {
	return std::format_to(ctx.out(), \(std::meta::str_lit(fmt)), \(args));
      }
    };
  });
}
consteval std::meta::decorator_result formattable(std::meta::info) { return std::meta::on_finalize(^^formattable_fin); }

consteval void hashable_fin(std::meta::info cls) {
  std::meta::token_sequence mix = ^^{ std::size_t h = 17; };
  for (auto m : nonstatic_data_members_of(cls, std::meta::access_context::unchecked())) {
    auto mn = std::meta::id(identifier_of(m));
    mix += ^^{ h = h * 31 + std::hash<\(type_of(m))>{}(k.\(mn)); };
  }
  std::meta::queue_injection(^^::, ^^{
    template <>
    struct std::hash<\(cls)> {
      std::size_t operator()(const \(cls)& k) const noexcept { \(mix) return h; }
    };
  });
}
consteval std::meta::decorator_result hashable(std::meta::info) { return std::meta::on_finalize(^^hashable_fin); }

@formattable struct Point { int x; int y; };

namespace geo {
  @formattable @hashable struct Key {
    int a;
    long b;
    bool operator==(const Key&) const = default;
  };
}

int main() {
  std::string s = std::format("{} and {}", Point{1, 2}, geo::Key{3, 4});
  std::printf("%s\n", s.c_str());
  if (s != "Point{x=1, y=2} and Key{a=3, b=4}") __builtin_abort();
  std::unordered_set<geo::Key> set{{1, 2}, {1, 2}, {2, 1}};
  if (set.size() != 2) __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: Point{x=1, y=2} and Key{a=3, b=4}
