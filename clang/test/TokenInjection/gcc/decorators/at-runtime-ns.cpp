// Converted from gcc/testsuite/g++.dg/decorators/at-runtime-ns.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// std::meta::at_runtime: names in the statements are looked up in the namespace enclosing the decorated declaration (for a member, the namespace enclosing the outermost class), not in the namespace of the decorator; from a consteval block, in the namespace enclosing the block

#include <meta>
#include <cstdio>

namespace lib {
  int hits = 0;
  void reg() { hits += 100; }	// Not this one.
  consteval void registered_fin(std::meta::info) {
    std::meta::at_runtime(^^{ reg(); });
  }
consteval std::meta::decorator_result registered(std::meta::info) { return std::meta::on_finalize(^^registered_fin); }
}

namespace app {
  int hits = 0;
  void reg() { ++hits; }
  @lib::registered struct Widget { };
  struct Outer {
    @lib::registered void member();
  };
  template <class T> @lib::registered struct Box { T v; };
  Box<int> b;
}

namespace other {
  int hits = 0;
  consteval { std::meta::at_runtime(^^{ ++hits; }); }
}

int main() {
  std::printf("%d %d %d\n", app::hits, lib::hits, other::hits);
  if (app::hits != 3 || lib::hits != 0 || other::hits != 1)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: 3 0 1
