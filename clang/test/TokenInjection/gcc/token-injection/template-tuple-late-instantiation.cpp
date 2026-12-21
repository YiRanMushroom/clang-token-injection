// Converted from gcc/testsuite/g++.dg/token-injection/template-tuple-late-instantiation.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support %s -o %t
// RUN: %t
// P4380R1 §2.1 — a class template first instantiated after the translation unit has been parsed still gets its injection
// No parser is active when `Tuple<short, long>` is instantiated: injection
// must not depend on one.

#include <cstddef>
#include <meta>

template <class... Ts>
struct Tuple {
  consteval {
    std::meta::info types[] = {^^Ts...};
    for (std::size_t i = 0; i != sizeof...(Ts); ++i) {
      queue_injection(^^{ \(types[i]) \(std::meta::id("_", i)); });
    }
  }
};

// Tuple<T, long> is only named in a dependent context; the body of use<short>
// is instantiated at the end of the translation unit.
template <class T>
long use(T v) {
  Tuple<T, long> t{v, 40};
  return t._0 + t._1;
}

int main() {
  if (use<short>(2) != 42) __builtin_abort();
}
