// Converted from gcc/testsuite/g++.dg/decorators/exit-template.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// X2 decorators exit — template <class T> @value struct Box (decorator after the template-head): the decorator runs on each specialization while it is open, sees its data members with the arguments substituted, and adds members to it (the version that makes the data members private under new names is exit-template-needs-remove.C)

#include <meta>
#include <gtl/tokens>
#include <compare>
#include <type_traits>

consteval std::meta::decorator_result value(std::meta::info cls) {
  auto ctx = std::meta::access_context::unchecked();
  auto name = std::meta::id(identifier_of(template_of(cls)));
  std::meta::token_sequence getters = ^^{ };
  auto params = gtl::list_builder(^^{ , });
  auto inits = gtl::list_builder(^^{ , });
  for (auto m : nonstatic_data_members_of(cls, ctx)) {
    auto id = std::meta::id(identifier_of(m));
    auto getter = std::meta::id("get_", identifier_of(m));
    getters += ^^{ constexpr const \(type_of(m))& \(getter)() const { return \(id); } };
    params += ^^{ \(type_of(m)) \(id) };
    inits += ^^{ \(id)(\(id)) };
  }
  return std::meta::add_members(^^{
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
static_assert(std::is_same_v<decltype(Box<double>(1.5, 2).get_v()), const double&>);
static_assert(std::is_same_v<decltype(Box<long>(1, 2).get_v()), const long&>);
static_assert(Box<int>(1, 2) < Box<int>(1, 3));
static_assert(nonstatic_data_members_of(^^Box<char>, std::meta::access_context::unchecked()).size() == 2);
static_assert(template_of(^^Box<int>) == ^^Box);

// The specialization depends on the arguments: one data member per type.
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
  if (b.get_v() != 2.5 or b.get_tag() != 7 or b != Box<double>(2.5, 7)) __builtin_abort();
  Pair<int, char> p(1, 'x');
  if (p.get_first() != 1 or p.get_second() != 'x') __builtin_abort();
}
