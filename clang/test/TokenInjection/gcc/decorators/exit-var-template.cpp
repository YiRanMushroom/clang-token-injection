// Converted from gcc/testsuite/g++.dg/decorators/exit-var-template.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// X2 decorators round 2 exit — template <class T> @m constexpr T v = ...: the decorators run on each specialization (v<int>, v<double>) when it is named, for their effects (the version that changes the value is exit-var-template-needs-set_initializer.C)

#include <meta>
#include <type_traits>

// Sees the specialization, usable in a constant expression, and records
// its value next to the template.
consteval void record_fin(std::meta::info v) {
  std::meta::queue_injection(^^{
    constexpr auto \(std::meta::id("seen_", display_string_of(type_of(v)).size())) = \(v);
  });
}
consteval std::meta::decorator_result record(std::meta::info v) {
  if (not is_variable(v) or not has_template_arguments(v)) throw "not the specialization";
  if (identifier_of(template_of(v)) != "pi") throw "wrong template";
  return std::meta::on_finalize(^^record_fin);
}

template <class T>
@record constexpr T pi = T(3.14159);

static_assert(pi<int> == 3);
static_assert(pi<double> == 3.14159);
static_assert(std::is_same_v<decltype(pi<long>), const long>);
// "const int" and "const double" have different lengths.
static_assert(seen_9 == 3 and seen_12 == 3.14159);

consteval std::meta::decorator_result same(std::meta::info) { return std::meta::keep(); }
template <class T>
@same constexpr T zero = T();
static_assert(zero<int> == 0 and zero<char> == 0);

int main() {
  double d = pi<double>;
  if (d < 3.14 or d > 3.15 or pi<int> != 3) __builtin_abort();
}
