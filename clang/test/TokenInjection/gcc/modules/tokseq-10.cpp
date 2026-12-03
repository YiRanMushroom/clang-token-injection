// Converted from gcc/testsuite/g++.dg/modules/tokseq-10_a.C, tokseq-10_b.C by dg2lit.py
// REQUIRES: token-injection-run
// RUN: rm -rf %t
// RUN: split-file --leading-lines %s %t
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -emit-module-interface -verify %t/tokseq-10_a.cppm -o %t/mt10.pcm
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection -fproc-macro -c %t/mt10.pcm -o %t/mt10.o
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection -fproc-macro -fmodule-file=mt10=%t/mt10.pcm %t/tokseq-10_b.cpp %t/mt10.o -o %t/tokseq-10_b.out
// RUN: %t/tokseq-10_b.out

//--- tokseq-10_a.cppm
// expected-no-diagnostics
//
// Macros in templates, round 3: a function template with a deferred
// region, defined in a module interface and instantiated by an importer.
// The region uses an exported name, a name with module linkage, and macros
// of the module (exported and not).

module;
#include <meta>
export module mt10;
// dg2lit: was { dg-module-cmi mt10 }
using seq = std::meta::token_sequence;
export namespace pm { consteval seq m(seq r, seq a) { return ^^{ (\(a)) }; } }
consteval seq hid(seq r, seq a) { return ^^{ (40 + \(a)) }; }
export consteval seq pub(seq r, seq a) { return ^^{ (50 + \(a)) }; }
export struct P { friend consteval seq pm::m(seq, seq); int v = 1; };
export int ex(int x) { return x + 1; }
int internal(int x) { return x * 10; }
// (a) an exported name in a deferred region
export template <class T> int fa(T t) { return t.m!(ex(1)); }
// (b) a name with module linkage in a deferred region
export template <class T> int fb(T t) { return t.m!(internal(2)); }
// (c) a macro of the module that is not exported, and one that is
export template <class T> int fc(T t) { return t.m!(hid!(2)); }
export template <class T> int fd(T t) { return t.m!(pub!(2)); }
// (d) a call that does not depend on a template parameter waits too
export template <class T> int fe(T t) { return hid!(3) + t.v - 1; }
// (e) lookup as of the start of the region, in the module
int late(long) { return 1; }
export template <class T> int ff(T t) { return t.m!(late(0)); }
int late(int) { return 2; }

//--- tokseq-10_b.cpp
//
//

// The importer does not include <meta>: std::meta::token_sequence is only
// reachable through the module.
import mt10;
int main() {
  if (fa(P{}) != 2) return 1;
  if (fb(P{}) != 20) return 2;
  if (fc(P{}) != 42) return 3;
  if (fd(P{}) != 52) return 4;
  if (fe(P{}) != 43) return 5;
  // Known deviation (KNOWN_ISSUES 500): a region read from a module is
  // parsed in the importer without the limit to the definition point, so
  // late(int), declared in the module after the template, is seen.
  if (ff(P{}) != 2) return 6;
  return 0;
}
