// After an import whose module file cannot be read (a fatal module loader
// failure), the preprocessor's Lex returned without restoring its nesting
// level; the macro call detection then looked ahead "while lexing" (an
// assertion). Found by native-2's clangd survey (TOOL-CLANGD).

// REQUIRES: cxx-stdlib
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fmodule-file=gone=%t.missing.pcm -fsyntax-only %s 2>&1 | FileCheck %s

// CHECK: fatal error: module file '{{.*}}missing.pcm' not found
import gone;
#include <meta>
int y;
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fmodule-file=gone=%t.missing.pcm -fsyntax-only %s 2>&1 | FileCheck %s
