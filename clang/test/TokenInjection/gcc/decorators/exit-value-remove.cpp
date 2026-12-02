// Converted from gcc/testsuite/g++.dg/decorators/exit-value-remove.C by dg2lit.py
// REQUIRES: token-injection-run
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection -fmetaclass %s -o %t
// RUN: %t
// @value on the open class (ported from the prototype model): private data
// members, a constructor from all of them, getters and defaulted
// comparisons, with remove + add_members.

#include <meta>
#include <compare>
#include <type_traits>

// @value on the open class: its data members are replaced with private
// `name_` members, and a constructor from all of them, getters and
// defaulted comparisons are added (remove + add_members).
consteval std::meta::decorator_result value(std::meta::info cls) {
  auto ctx = std::meta::access_context::unchecked();
  auto name = std::meta::id(has_template_arguments(cls) ? identifier_of(template_of(cls)) : identifier_of(cls));
  std::meta::token_sequence data = ^^{ };
  std::meta::token_sequence getters = ^^{ };
  auto params = std::meta::list_builder(^^{ , });
  auto inits = std::meta::list_builder(^^{ , });
  for (auto m : nonstatic_data_members_of(cls, ctx)) {
    auto id = std::meta::id(identifier_of(m));
    auto member = std::meta::id(identifier_of(m), "_");
    data += ^^{ \(type_of(m)) \(member); };
    getters += ^^{ constexpr const \(type_of(m))& \(id)() const { return \(member); } };
    params += ^^{ \(type_of(m)) \(id) };
    inits += ^^{ \(member)(\(id)) };
    std::meta::remove(m);
  }
  return std::meta::add_members(^^{
  private:
    \(data)
  public:
    constexpr \(name)(\(params)) : \(inits) {}
    \(getters)
    constexpr bool operator==(const \(name)&) const = default;
    constexpr auto operator<=>(const \(name)&) const = default;
  });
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
