// Converted from gcc/testsuite/g++.dg/modules/tokseq-6_a.C, tokseq-6_b.C by dg2lit.py
// XFAIL: *
// clang: needs decorators and define_outside across modules (T4-DEC, T1-INJECT, T6-DEC).
// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t
// RUN: split-file --leading-lines %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -Xclang -fmetaclass --precompile -Xclang -verify %t/tokseq-6_a.cppm -o %t/ex.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -Xclang -fmetaclass -c %t/ex.pcm -o %t/ex.o
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro -Xclang -fmetaclass -fmodule-file=ex=%t/ex.pcm %t/tokseq-6_b.cpp %t/ex.o -o %t/tokseq-6_b.out
// RUN: %t/tokseq-6_b.out

//--- tokseq-6_a.cppm
// expected-no-diagnostics
//
// export on ordinary declarations in injected tokens (define_outside,
// queue_injection, a raw-token macro) exports them; the names import and
// module used as identifiers in injected tokens are not module declarations.

module;
#include <meta>
export module ex;
// dg2lit: was { dg-module-cmi ex }
using namespace std::meta;

// export in tokens injected at namespace scope of the module purview
consteval decorator_result outside(info e) {
  return define_outside(^^{ export constexpr int \(id(identifier_of(e), "_out")) = 11; });
}
@outside struct B {};
consteval { queue_injection(^^{ export int from_qi() { return 2; } }); }
consteval std::meta::token_sequence mk(std::meta::token_sequence, std::meta::token_sequence) {
  return ^^{ export struct FromMacro { int v = 3; }; };
}
mk!();
consteval { queue_injection(^^{
export namespace exns { int g() { return 4; } }
int not_exported() { return 5; }
}); }
// tokens that are not module declarations: identifiers named import/module
consteval { queue_injection(^^{ export int import = 6; export int module = 7; export int sum() { return import + module; } }); }

//--- tokseq-6_b.cpp
//
//

import ex;
static_assert(B_out == 11);
// The function injected without export is not visible here.
int not_exported() { return 50; }
int main() {
  if (not_exported() != 50)
    return 2;
  if (from_qi() != 2 || FromMacro{}.v != 3 || exns::g() != 4 || sum() != 13)
    return 1;
  return 0;
}
