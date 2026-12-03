// The expansion kind of injected tokens survives a PCH: a note pointing into
// tokens injected in the header is followed by the injection note of its
// kind.

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -x c++-header -emit-pch -o %t/h.pch %t/h.h
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -fno-caret-diagnostics -include-pch %t/h.pch %t/main.cpp 2>&1 | FileCheck %s
// Without the PCH: the same output.
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -fno-caret-diagnostics -include %t/h.h %t/main.cpp 2>&1 | FileCheck %s

// CHECK: main.cpp:2:3: warning: 'old' is deprecated
// CHECK-NEXT: h.h:1:9: note: 'old' has been explicitly marked deprecated here
// CHECK-NEXT: h.h:1:42: note: expanded from here
// CHECK-NEXT: h.h:1:9: note: in token sequence injected here
// CHECK-NEXT: main.cpp:3:3: warning: 'older' is deprecated
// CHECK-NEXT: h.h:2:9: note: 'older' has been explicitly marked deprecated here
// CHECK-NEXT: h.h:2:42: note: expanded from here
// CHECK-NEXT: h.h:2:9: note: in expansion of macro '__builtin_ti_test_generic1'

//--- h.h
int h = __builtin_ti_test_generic1(2, "[[deprecated]] void old();");
int k = __builtin_ti_test_generic1(1, "[[deprecated]] void older();");
//--- main.cpp
void use() {
  old();
  older();
}
