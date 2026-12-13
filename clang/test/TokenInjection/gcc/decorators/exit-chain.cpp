// Converted from gcc/testsuite/g++.dg/decorators/exit-chain.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// @value @value_check: value runs first and replaces the class
// (std::meta::replace); value_check, which has not run yet, runs on the new
// class at its closing brace, checks it and keeps it.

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
// Asserts that its input is a value class (comparable, every data member
// private) and keeps it.
consteval std::meta::decorator_result value_check(std::meta::info proto) {
  auto ctx = std::meta::access_context::unchecked();
  bool eq = false;
  for (auto m : members_of(proto, ctx))
    if (is_operator_function(m) and operator_of(m) == std::meta::operators::op_equals_equals)
      eq = true;
  if (not eq)
    throw "value_check: no operator==";
  for (auto m : nonstatic_data_members_of(proto, ctx))
    if (not is_private(m))
      throw "value_check: public data member";
  return std::meta::keep();
}

@value @value_check struct Money {
  long cents;
  int currency;
};

static_assert(std::is_constructible_v<Money, long, int>);
static_assert(Money(150, 1).cents() == 150);
static_assert(Money(1, 1) < Money(2, 1));
static_assert(identifier_of(^^Money) == "Money");

int main() {
  Money m(250, 978);
  if (m.cents() != 250 or m.currency() != 978 or m != Money(250, 978))
    __builtin_abort();
}
