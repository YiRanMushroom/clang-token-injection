// Converted from gcc/testsuite/g++.dg/decorators/merge6-at-runtime-results.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// std::meta::at_runtime from the decorator application paths
// (annotate-extras with decorator-grammar): a decorator that returns keep,
// one that returns define_outside, an on_finalize metafunction, an
// on_instantiation metafunction, a decorator macro, a decorator on a
// member; the statements are parsed in the namespace enclosing the
// decorated declaration, not in the decorator's namespace.

#include <meta>
#include <cstdio>

using namespace std::meta;

namespace lib {
  int hits = 0;
  void reg() { hits += 100; }	// Not this one.
  consteval decorator_result reg_dr(info) {
    at_runtime(^^{ reg(); });
    return keep();
  }
  consteval void reg_void(info) { at_runtime(^^{ reg(); }); }
  consteval decorator_result reg_then(info) { return on_finalize(^^reg_void); }
  consteval decorator_result reg_inst(info) { return on_instantiation(^^reg_void); }
  consteval decorator_result same(info) { return keep(); }
  @std::meta::macro consteval token_sequence reg_macro(token_sequence, token_sequence) {
    at_runtime(^^{ reg(); });
    return ^^{ @lib::same };
  }
  // Defines the declared function.
  consteval decorator_result reg_define(info p) {
    at_runtime(^^{ reg(); });
    return define_outside(^^{ int \(id(identifier_of(p)))() { return 4; } });
  }
}

namespace app {
  int hits = 0;
  void reg() { ++hits; }
  @lib::reg_dr int f();
  @lib::reg_dr @lib::same int g();
  @lib::reg_then int h();
  @lib::reg_define int k();
  @lib::reg_inst template <class T> struct Box { T v; };
  Box<int> b1;
  Box<long> b2;
  @lib::reg_macro!() int fm();
  struct Outer {
    @lib::reg_dr void m();
    @lib::reg_macro() int gm();
  };
}

int main() {
  std::printf("%d %d %d\n", app::hits, lib::hits, app::k());
  if (app::hits != 9 || lib::hits != 0 || app::k() != 4)
    __builtin_abort ();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: 9 0 4
