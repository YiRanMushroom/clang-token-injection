// Converted from gcc/testsuite/g++.dg/token-injection/template-variant-switch-template.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support %s -o %t
// RUN: %t
// A switch over the alternatives of any std::variant, generated when the
// function template is instantiated: block-scope injection at instantiation.

#include <meta>
#include <string>
#include <utility>
#include <variant>

template<class F, class V>
constexpr decltype(auto) visit1(F&& f, V&& v) {
  consteval {
    std::meta::token_sequence cases = ^^{ };
    for (std::size_t i = 0; i < std::variant_size_v<std::remove_cvref_t<V>>; ++i)
      cases += ^^{ case \(std::meta::reflect_constant(i)): return std::forward<F>(f)(std::get<(\(std::meta::reflect_constant(i)))>(std::forward<V>(v))); };
    std::meta::queue_injection(^^{ switch (v.index()) { \(cases) default: std::unreachable(); } });
  }
}

struct Name {
  constexpr int operator()(int) const { return 1; }
  constexpr int operator()(double) const { return 2; }
  constexpr int operator()(const char*) const { return 3; }
};

// Which value category reaches the functor.
struct Cat {
  constexpr int operator()(int&) const { return 10; }
  constexpr int operator()(const int&) const { return 20; }
  constexpr int operator()(int&&) const { return 30; }
};

using V1 = std::variant<int>;
using V3 = std::variant<int, double, const char*>;

static_assert(visit1(Name(), V3(1)) == 1);
static_assert(visit1(Name(), V3(1.0)) == 2);
static_assert(visit1(Name(), V3("s")) == 3);
static_assert(visit1(Cat(), V1(1)) == 30);
constexpr V1 cv1 = 5;
static_assert(visit1(Cat(), cv1) == 20);
static_assert(visit1([](int i) { return i + 1; }, cv1) == 6);

// decltype(auto): a reference comes back as a reference.
struct Ref { constexpr int& operator()(int& i) const { return i; } };
V1 gv = 3;
static_assert(std::same_as<decltype(visit1(Ref(), gv)), int&>);
static_assert(std::same_as<decltype(visit1(Name(), gv)), int>);

template <int N> struct Alt { int v = N; };
template <class... Ts> struct Sum : Ts... { using Ts::operator()...; };
#define A4(n) Alt<n>, Alt<n + 1>, Alt<n + 2>, Alt<n + 3>
#define A20(n) A4(n), A4(n + 4), A4(n + 8), A4(n + 12), A4(n + 16)
using V40 = std::variant<A20(0), A20(20)>;
struct Get { template <int N> constexpr int operator()(const Alt<N>& a) const { return a.v * 2; } };
static_assert(visit1(Get(), V40(Alt<39>())) == 78);
static_assert(visit1(Get(), V40(Alt<0>())) == 0);

int main() {
  V3 a = 7, b = 1.5, c = "x";
  if (visit1(Name(), a) != 1 || visit1(Name(), b) != 2 || visit1(Name(), c) != 3)
    __builtin_abort();
  V1 m = 1;
  const V1 k = 1;
  if (visit1(Cat(), m) != 10 || visit1(Cat(), k) != 20 || visit1(Cat(), std::move(m)) != 30)
    __builtin_abort();
  visit1(Ref(), m) = 9;
  if (std::get<0>(m) != 9) __builtin_abort();
  for (int i = 0; i < 40; i += 13) {
    V40 v = i == 0 ? V40(Alt<0>()) : i == 13 ? V40(Alt<13>()) : i == 26 ? V40(Alt<26>()) : V40(Alt<39>());
    if (visit1(Get(), v) != 2 * i) __builtin_abort();
  }
  std::string s = visit1([](auto&& x) { return std::string(sizeof(x), 'a'); }, V3(1.0));
  if (s.size() != sizeof(double)) __builtin_abort();
}
