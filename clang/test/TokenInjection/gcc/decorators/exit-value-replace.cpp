// Converted from gcc/testsuite/g++.dg/decorators/exit-value-replace.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// @value replaces the class (std::meta::replace): private data members, a
// constructor from all of them, getters and defaulted comparisons.

#include <meta>
#include <gtl/tokens>
#include <compare>
#include <type_traits>

// @value: the class is replaced (std::meta::replace) by one with private
// `name_` data members, a constructor from all of them, getters and
// defaulted comparisons.
consteval std::meta::decorator_result value(std::meta::info cls) {
  auto ctx = std::meta::access_context::unchecked();
  auto name = std::meta::id(has_template_arguments(cls) ? identifier_of(template_of(cls)) : identifier_of(cls));
  std::meta::token_sequence data = ^^{ };
  std::meta::token_sequence getters = ^^{ };
  auto params = gtl::list_builder(^^{ , });
  auto inits = gtl::list_builder(^^{ , });
  for (auto m : nonstatic_data_members_of(cls, ctx)) {
    auto id = std::meta::id(identifier_of(m));
    auto member = std::meta::id(identifier_of(m), "_");
    data += ^^{ \(type_of(m)) \(member); };
    getters += ^^{ constexpr const \(type_of(m))& \(id)() const { return \(member); } };
    params += ^^{ \(type_of(m)) \(id) };
    inits += ^^{ \(member)(\(id)) };
  }
  return std::meta::replace(^^{ struct \(name) {
  private:
    \(data)
  public:
    constexpr \(name)(\(params)) : \(inits) {}
    \(getters)
    constexpr bool operator==(const \(name)&) const = default;
    constexpr auto operator<=>(const \(name)&) const = default;
  }; });
}
@value struct Point {
  int x;
  int y;
};

static_assert(not std::is_aggregate_v<Point>);
static_assert(std::is_constructible_v<Point, int, int>);
static_assert(not std::is_default_constructible_v<Point>);
static_assert(std::is_same_v<decltype(Point(1, 2).x()), const int&>);
static_assert(nonstatic_data_members_of(^^Point, std::meta::access_context::unchecked()).size() == 2);
static_assert(is_private(nonstatic_data_members_of(^^Point, std::meta::access_context::unchecked())[0]));

constexpr Point a(1, 2), b(1, 3);
static_assert(a.x() == 1 and a.y() == 2);
static_assert(a == Point(1, 2) and a != b and a < b);

@value struct Person {
  const char* name;
  int age;
};

int main() {
  Person p("Ada", 36);
  Person q("Ada", 37);
  if (p.age() != 36 or p == q or not (p < q)) __builtin_abort();
  Point c(5, -1);
  if (c.x() + c.y() != 4 or (c <=> Point(5, -1)) != 0) __builtin_abort();
}
