// The freeze of completed classes (SemaOpenEntity.h) and a class definition of
// an imported module merged into a visible definition here: the definitions of
// <meta> (std::meta::exception) of a module built with the bytecode
// interpreter and of a translation unit using the classic one differ in some
// definition data bits, which the AST reader merges after the completion of
// the class here. That is no change by token injection: the check at the end
// of the translation unit accepts it (assertions builds failed it).

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter --precompile %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fno-experimental-new-constant-interpreter -fsyntax-only -fmodule-file=m=%t/m.pcm -Xclang -verify %t/main.cpp

//--- m.cppm
module;
#include <meta>
export module m;
export int g();

//--- main.cpp
// expected-no-diagnostics
#include <meta>
import m;
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexperimental-new-constant-interpreter --precompile %t/m.cppm -o %t/m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fno-experimental-new-constant-interpreter -fsyntax-only -fmodule-file=m=%t/m.pcm -Xclang -verify %t/main.cpp
