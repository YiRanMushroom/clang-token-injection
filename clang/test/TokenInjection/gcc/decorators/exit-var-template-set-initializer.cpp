// Converted from gcc/testsuite/g++.dg/decorators/exit-var-template-set-initializer.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// X2 decorators round 2 exit (ported to set_initializer, open-entity) —
// template <class T> @m constexpr T v = ...: the decorator runs on each
// specialization (v<int>, v<double>) when it is named, before its
// initializer is instantiated, and replaces that initializer; the written
// one is initializer_tokens_of, with the template parameter bound when it
// is parsed

#include <meta>
#include <type_traits>

using namespace std::meta;

// Doubles the value.
consteval decorator_result doubled(info v) {
  if (!is_open(v)) throw "closed";
  auto old = initializer_tokens_of(v);	// = T(3.14159)
  token_sequence e;
  for (std::size_t i = 1; i < old.size(); ++i)
    e += token_sequence{old[i]};
  set_initializer(v, ^^{ = 2 * (\tokens(e)) });
  return keep();
}

template <class T>
@doubled constexpr T pi = T(3.14159);

static_assert(pi<int> == 6);
static_assert(pi<double> == 2 * 3.14159);
static_assert(std::is_same_v<decltype(pi<long>), const long>);

consteval decorator_result same(info) { return keep(); }
template <class T>
@same constexpr T zero = T();
static_assert(zero<int> == 0 and zero<char> == 0);

int main() {
  double d = pi<double>;
  if (d < 6.28 or d > 6.29 or pi<int> != 6) __builtin_abort();
}
