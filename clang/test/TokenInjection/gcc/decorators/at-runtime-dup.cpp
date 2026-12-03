// Converted from gcc/testsuite/g++.dg/decorators/at-runtime-dup.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// std::meta::at_runtime (seq, allow_duplicates): by default (true) every call runs; with false a token sequence equal to one queued before in the translation unit (bound elements included) is not queued again

#include <meta>
#include <cstdio>

using namespace std::meta;

int n1 = 0, n2 = 0, n3 = 0, n4 = 0;

// The same registration from two places, checked: once.
consteval { at_runtime(^^{ ++n1; }, false); }
consteval { at_runtime(^^{ ++n1; }, false); }

// Default: twice.
consteval { at_runtime(^^{ ++n2; }); at_runtime(^^{ ++n2; }); }

// Every instantiation queues identical tokens, checked: once.
consteval void once_fin(info) { at_runtime(^^{ ++n3; }, false); }
consteval std::meta::decorator_result once(std::meta::info) { return std::meta::on_finalize(^^once_fin); }
template <class T> @once struct B { };
B<int> b1;
B<char> b2;

// Different bound elements are different sequences: both.
consteval void each_fin(info c) { at_runtime(^^{ n4 += sizeof(\(c)); }, false); }
consteval std::meta::decorator_result each(std::meta::info) { return std::meta::on_finalize(^^each_fin); }
template <class T> @each struct C { T v[4]; };
C<int> c1;
C<char> c2;
C<int> c3;

int main() {
  std::printf("%d %d %d %d\n", n1, n2, n3, n4);
  if (n1 != 1 || n2 != 2 || n3 != 1 || n4 != 20)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: 1 2 1 20
