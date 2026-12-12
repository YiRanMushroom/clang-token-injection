// recon/spec/behavior.md 7.2, example 2: a decorator and a function that makes decorators may share
// a name; the one called with the info is chosen by overload resolution.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <string_view>
using namespace std::meta;

// In place of the example's `/* ... */` the lambda records the length of its name on the member,
// and the definition of property(info) (only declared in the example) records -1.
namespace qt {
  consteval decorator_result property(info m);                  // @qt::property
  consteval auto property(std::string_view name) {              // @qt::property("count")
    return [=](info m) consteval -> decorator_result { annotate(m, reflect_constant(int(name.size()))); return keep(); };
  }
}
consteval decorator_result qt::property(info m) {
  annotate(m, reflect_constant(-1));
  return keep();
}
struct C {
  @qt::property          int m_value;     // property(^^C::m_value)
  @qt::property("count") int m_n;         // property("count") is evaluated; the lambda is the decorator
};

consteval bool tagged(info e, int k) {
  auto a = annotations_of(e);
  return a.size() == 1 && extract<int>(a[0]) == k;
}
static_assert(tagged(^^C::m_value, -1));
static_assert(tagged(^^C::m_n, 5));
