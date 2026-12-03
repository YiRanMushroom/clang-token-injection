// Source locations of injected tokens: a diagnostic in injected tokens points
// at the injection site. The renderer shows each expansion level at its
// spelling ("expanded from here"); after the diagnostic, a note of its own per
// level made by an injection, at the site of that level, worded by the
// expansion kind (__builtin_ti_test_generic1(kind, "tokens")). The output is
// checked to see both.

// RUN: not %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -fno-caret-diagnostics %s 2>&1 | FileCheck %s

// Kind 2, an injected token sequence.
int inj = __builtin_ti_test_generic1(2, "int a = ;");
// CHECK: loc-notes.cpp:[[@LINE-1]]:11: error: expected expression
// CHECK-NEXT: loc-notes.cpp:[[@LINE-2]]:50: note: expanded from here
// CHECK-NEXT: loc-notes.cpp:[[@LINE-3]]:11: note: in token sequence injected here

// Kind 1, a macro call: the name is read at the start of the site.
int call = __builtin_ti_test_generic1(1, "int b = ;");
// CHECK-NEXT: loc-notes.cpp:[[@LINE-1]]:12: error: expected expression
// CHECK-NEXT: loc-notes.cpp:[[@LINE-2]]:51: note: expanded from here
// CHECK-NEXT: loc-notes.cpp:[[@LINE-3]]:12: note: in expansion of macro '__builtin_ti_test_generic1'

// Kinds 3 to 5.
int rt = __builtin_ti_test_generic1(3, "int c = ;");
// CHECK-NEXT: loc-notes.cpp:[[@LINE-1]]:10: error: expected expression
// CHECK-NEXT: note: expanded from here
// CHECK-NEXT: loc-notes.cpp:[[@LINE-3]]:10: note: in code queued by at_runtime here
int body = __builtin_ti_test_generic1(4, "int d = ;");
// CHECK-NEXT: loc-notes.cpp:[[@LINE-1]]:12: error: expected expression
// CHECK-NEXT: note: expanded from here
// CHECK-NEXT: loc-notes.cpp:[[@LINE-3]]:12: note: in function body set by set_body here
int init = __builtin_ti_test_generic1(5, "int e = ;");
// CHECK-NEXT: loc-notes.cpp:[[@LINE-1]]:12: error: expected expression
// CHECK-NEXT: note: expanded from here
// CHECK-NEXT: loc-notes.cpp:[[@LINE-3]]:12: note: in initializer set by set_initializer here

// Kind 0, a preprocessor macro: Clang's own wording.
int mac = __builtin_ti_test_generic1(0, "int f = ;");
// CHECK-NEXT: loc-notes.cpp:[[@LINE-1]]:11: error: expected expression
// CHECK-NEXT: note: expanded from macro '__builtin_ti_test_generic1'

// A semantic error.
int sem = __builtin_ti_test_generic1(2, "int g = undeclared_name;");
// CHECK-NEXT: loc-notes.cpp:[[@LINE-1]]:11: error: use of undeclared identifier 'undeclared_name'
// CHECK-NEXT: loc-notes.cpp:[[@LINE-2]]:50: note: expanded from here
// CHECK-NEXT: loc-notes.cpp:[[@LINE-3]]:11: note: in token sequence injected here

// Tokens relocated a second time (re-injected) keep their first locations:
// still one level, no new entry.
int again = __builtin_ti_test_generic1(18, "int h = ;");
// CHECK-NEXT: loc-notes.cpp:[[@LINE-1]]:13: error: expected expression
// CHECK-NEXT: loc-notes.cpp:[[@LINE-2]]:53: note: expanded from here
// CHECK-NEXT: loc-notes.cpp:[[@LINE-3]]:13: note: in token sequence injected here
// CHECK-NOT: note:

// Nested injection: the inner site is itself injected. The error is at the
// outermost site; the renderer's levels go from the outer level inward, the
// injection notes from the inner level outward (the inner site, written in
// the outer injection, has its own "expanded from here").
int nested = __builtin_ti_test_generic1(2, R"x(int n = __builtin_ti_test_generic1(1, R"(int z = ;)");)x");
// CHECK: loc-notes.cpp:[[@LINE-1]]:14: error: expected expression
// CHECK-NEXT: loc-notes.cpp:[[@LINE-2]]:56: note: expanded from here
// CHECK-NEXT: loc-notes.cpp:[[@LINE-3]]:97: note: expanded from here
// CHECK-NEXT: loc-notes.cpp:[[@LINE-4]]:14: note: in expansion of macro '__builtin_ti_test_generic1'
// CHECK-NEXT: loc-notes.cpp:[[@LINE-5]]:56: note: expanded from here
// CHECK-NEXT: loc-notes.cpp:[[@LINE-6]]:14: note: in token sequence injected here

// The guard: past the limit, injected tokens take the site's location, with
// one warning for the translation unit.
int limit = __builtin_ti_test_generic1(-1, "");
int over1 = __builtin_ti_test_generic1(2, "int i = ;");
// CHECK: loc-notes.cpp:[[@LINE-1]]:13: warning: too many injected tokens; injected code is no longer traced in diagnostics [-Wtoken-injection-locations]
// CHECK-NEXT: loc-notes.cpp:[[@LINE-2]]:13: error: expected expression
// CHECK-NOT: note:
int over2 = __builtin_ti_test_generic1(2, "int j = ;");
// CHECK-NOT: warning:
// CHECK: loc-notes.cpp:[[@LINE-2]]:13: error: expected expression
// CHECK-NOT: {{warning|note}}:
