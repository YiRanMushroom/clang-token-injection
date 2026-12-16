// Spec 3a.6 (R2 K9): -frelaxed-dependent-names has effect only with
// -fexperimental-macro-support; alone it is warned about.
// RUN: %clang -### -std=c++26 -freflection -ftoken-injection -frelaxed-dependent-names -fsyntax-only %s 2>&1 | FileCheck %s --check-prefix=ALONE
// RUN: %clang -### -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -frelaxed-dependent-names -fsyntax-only %s 2>&1 | FileCheck %s --check-prefix=WITH
// RUN: %clang -### -std=c++26 -freflection -ftoken-injection -frelaxed-dependent-names -fno-relaxed-dependent-names -fsyntax-only %s 2>&1 | FileCheck %s --check-prefix=WITH
// ALONE: warning: argument unused during compilation: '-frelaxed-dependent-names'
// WITH-NOT: argument unused
