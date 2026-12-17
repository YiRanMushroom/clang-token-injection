// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 7.2 (3791d26): any object callable with the info is a decorator, a
// lambda included; a name that denotes overloaded functions is called with
// the info by overload resolution.
#include <meta>
#include <string_view>
using namespace std::meta;

// A lambda in parentheses.
@([](info m) consteval -> decorator_result {
  return add_members(^^{ static constexpr int from_lambda = 1; });
}) struct L1 { };
static_assert(L1::from_lambda == 1);

// A constexpr variable holding a lambda.
constexpr auto lam = [](info) consteval -> decorator_result {
  return add_members(^^{ static constexpr int from_var = 2; });
};
@lam struct L2 { };
static_assert(L2::from_var == 2);

// A function returning a lambda, called after '@'.
consteval auto adding(int v) {
  return [=](info) consteval -> decorator_result {
    return add_members(^^{ static constexpr int added = \(reflect_constant(v)); });
  };
}
@adding(3) struct L3 { };
static_assert(L3::added == 3);

// Overloaded names: the decorator and the function that makes decorators.
namespace qt {
consteval decorator_result property(info m) {
  annotate(m, reflect_constant(1));
  return keep();
}
consteval auto property(std::string_view name) {
  return [=](info m) consteval -> decorator_result {
    annotate(m, reflect_constant(int(name.size())));
    return keep();
  };
}
} // namespace qt
struct C {
  @qt::property int m_value;
  @qt::property("count") int m_n;
};
static_assert(extract<int>(annotations_of(^^C::m_value)[0]) == 1);
static_assert(extract<int>(annotations_of(^^C::m_n)[0]) == 5);

// Overload resolution with the info: a template and a non-template.
template <class T> consteval decorator_result pick(T) {
  return add_members(^^{ static constexpr int which = 1; });
}
consteval decorator_result pick(info) {
  return add_members(^^{ static constexpr int which = 2; });
}
@pick struct P { };
static_assert(P::which == 2);

// No overload takes the info.
consteval decorator_result none(int);
consteval decorator_result none(std::string_view);
@none struct N { };   // expected-error {{}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
