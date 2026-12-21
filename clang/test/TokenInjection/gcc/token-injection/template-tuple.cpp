// Converted from gcc/testsuite/g++.dg/token-injection/template-tuple.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support %s -o %t
// RUN: %t
// P4380R1 §2.1 — Tuple<Ts...>: storage injected into a class template (example from P3294R2 §4.7)

#include <cstddef>
#include <meta>
#include <type_traits>
#include <vector>

template <class... Ts>
struct Tuple {
  consteval {
    // A vector, not the P3294R2 array: `info types[] = {^^Ts...}` has zero
    // length for Tuple<>.
    std::vector<std::meta::info> types = {^^Ts...};
    for (std::size_t i = 0; i != types.size(); ++i) {
      queue_injection(^^{ [[no_unique_address]] \(types[i]) \(std::meta::id("_", i)); });
    }
  }
};

struct Empty {};

static_assert(std::is_same_v<decltype(Tuple<int, char>::_0), int>);
static_assert(std::is_same_v<decltype(Tuple<int, char>::_1), char>);
static_assert(std::is_same_v<decltype(Tuple<double>::_0), double>);
static_assert(std::is_same_v<decltype(Tuple<int&, const char*>::_0), int&>);
static_assert(sizeof(Tuple<int, Empty>) == sizeof(int));
static_assert(nonstatic_data_members_of(^^Tuple<int, char, long>,
                                        std::meta::access_context::unchecked()).size() == 3);
static_assert(nonstatic_data_members_of(^^Tuple<>,
                                        std::meta::access_context::unchecked()).empty());

constexpr Tuple<int, char, double> ct{1, 'x', 2.5};
static_assert(ct._0 == 1 && ct._1 == 'x' && ct._2 == 2.5);

// Nested: an injected member whose type is itself an injected-into specialization.
static_assert(std::is_same_v<decltype(Tuple<Tuple<int>, int>::_0), Tuple<int>>);

int main() {
  Tuple<int, long> t{1, 2};
  t._0 += 41;
  if (t._0 != 42 || t._1 != 2) __builtin_abort();
}
