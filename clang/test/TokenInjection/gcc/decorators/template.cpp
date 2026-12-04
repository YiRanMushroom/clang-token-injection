// Converted from gcc/testsuite/g++.dg/decorators/template.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// X2 — class templates: the decorators after the template-head run on each specialization while it is open, with the decorator expressions substituted; chains, bases, member templates, X1 on a specialization

#include <meta>
#include <type_traits>

using result = std::meta::decorator_result;

// A decorator that depends on the template argument.
template <class Extra>
struct add_member_fn {
  consteval result operator()(std::meta::info) const {
    return std::meta::add_members(^^{ \(^^Extra) extra {}; });
  }
};
template <class Extra>
constexpr add_member_fn<Extra> add_member{};

template <class T>
@add_member<T> struct Holder {
  int id;
};
static_assert(std::is_same_v<decltype(Holder<double>::extra), double>);
static_assert(std::is_same_v<decltype(Holder<char>::extra), char>);
static_assert(std::is_same_v<decltype(Holder<char>::id), int>);

// A chain in a template: the second decorator sees the member the first
// added (the specialization is open, changes are visible at once).
consteval result sees_extra(std::meta::info spec) {
  if (nonstatic_data_members_of(spec, std::meta::access_context::unchecked()).size() != 2)
    throw "extra is not there";
  return std::meta::keep();
}
template <class T>
@add_member<T> @sees_extra struct Chained {
  T v;
};
static_assert(std::is_same_v<decltype(Chained<long>::v), long>);
static_assert(std::is_same_v<decltype(Chained<long>::extra), long>);

// The written body of a specialization, as tokens.
consteval result body_size(std::meta::info spec) {
  auto n = member_specification_tokens_of(class_definition_of(spec)).size();
  return std::meta::add_members(^^{ static constexpr unsigned tokens = \(std::meta::reflect_constant(n)); });
}
template <class T>
@body_size struct Measured { T a; T b; };
static_assert(Measured<int>::tokens == 6);

// A base-clause that depends on the template parameter: the open
// specialization has its base.
template <class T> struct Base { T b = 3; };
consteval result getter(std::meta::info spec) {
  if (bases_of(spec, std::meta::access_context::unchecked()).size() != 1)
    throw "specialization without its base";
  return std::meta::add_members(^^{ constexpr auto get() const { return this->b; } });
}
template <class T>
@getter struct Derived : Base<T> { };
static_assert(std::is_base_of_v<Base<short>, Derived<short>>);
static_assert(Derived<int>{}.get() == 3);

consteval result marked(std::meta::info) {
  return std::meta::add_members(^^{ static constexpr bool seen = true; });
}
// A member template of a non-template class.
struct Outer {
  template <class T>
  @marked struct Inner { T x; };
};
static_assert(std::is_same_v<decltype(Outer::Inner<bool>::x), bool>);
static_assert(Outer::Inner<bool>::seen);

int main() {
  Holder<int> h;
  h.extra = 4;
  Chained<int> c;
  c.v = 1;
  if (h.extra + c.v != 5 or Derived<long>{}.get() != 3) __builtin_abort();
}
