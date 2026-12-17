// The token sequence header, included implicitly by its absolute path, with
// a relative -working-directory: the predefines' includer directory "." is
// not found there; the include needs none (it asserted in
// LookupHeaderIncludeOrImport, upstream code, for any -include).
// RUN: rm -rf %t && mkdir -p %t/sub && cd %t
// RUN: %clang -std=c++26 -freflection -ftoken-injection -working-directory=sub -fsyntax-only %s
// RUN: %clang -std=c++26 -working-directory=sub -include %s -fsyntax-only %s
#ifndef ONCE
#define ONCE
int x;
#endif
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && mkdir -p %t/sub && cd %t
// RUN: %clang -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -working-directory=sub -fsyntax-only %s
// RUN: %clang -std=c++26 -working-directory=sub -include %s -fsyntax-only %s
