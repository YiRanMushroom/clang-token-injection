// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

// A diagnostic that names an annotation ([[=expr]], which has no attribute
// name) calls it "annotation" (it dereferenced a null name before:
// FIX-CRASH-ANNOT-NONAME). An annotation on a statement is ignored with a
// warning, as the GCC fork does.

int f(int x) {
  [[=1]]; // expected-warning {{annotation attribute ignored}}
  [[=2]] return x; // expected-warning {{annotation attribute ignored}}
}

struct F {};
struct I : [[=1]] F {};
