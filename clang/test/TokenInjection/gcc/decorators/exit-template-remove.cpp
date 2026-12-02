// Converted from gcc/testsuite/g++.dg/decorators/exit-template-remove.C by dg2lit.py
// REQUIRES: token-injection-run
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection -fmetaclass %s -o %t
// RUN: %t
// template <class T> @value struct Box (decorator after the template-head):
// the decorator runs on each specialization while it is open, removes its
// data members and adds the value-class members.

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
template <class T>
@value struct Box {
  T v;
  int tag;
};

static_assert(std::is_constructible_v<Box<double>, double, int>);
static_assert(std::is_same_v<decltype(Box<double>(1.5, 2).v()), const double&>);
static_assert(std::is_same_v<decltype(Box<long>(1, 2).v()), const long&>);
static_assert(Box<int>(1, 2) < Box<int>(1, 3));
static_assert(nonstatic_data_members_of(^^Box<char>, std::meta::access_context::unchecked()).size() == 2);
static_assert(template_of(^^Box<int>) == ^^Box);

// The prototype depends on the arguments: one data member per type.
template <class... Ts>
struct Tuple;
template <class A, class B>
@value struct Pair {
  A first;
  B second;
};
static_assert(std::is_constructible_v<Pair<int, const char*>, int, const char*>);

int main() {
  Box<double> b(2.5, 7);
  if (b.v() != 2.5 or b.tag() != 7 or b != Box<double>(2.5, 7)) __builtin_abort();
  Pair<int, char> p(1, 'x');
  if (p.first() != 1 or p.second() != 'x') __builtin_abort();
}
