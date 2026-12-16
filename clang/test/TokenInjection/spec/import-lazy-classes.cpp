// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: %{cc} --precompile m.cppm -o m.pcm
// RUN: %{cc} -fsyntax-only -Xclang -verify -fmodule-file=m=m.pcm -Xclang -error-on-deserialized-decl=Derived -Xclang -error-on-deserialized-decl=Derived2 -Xclang -error-on-deserialized-decl=Base empty.cpp
// RUN: %{cc} -fsyntax-only -Xclang -print-stats -fmodule-file=m=m.pcm empty.cpp 2>&1 | FileCheck %s
// RUN: %{cc} -x c++-header h.h -o h.pch
// RUN: %{cc} -fsyntax-only -Xclang -verify -include-pch h.pch -Xclang -error-on-deserialized-decl=Derived -Xclang -error-on-deserialized-decl=Derived2 empty-pch.cpp
//
// CHECK-MODULE-LAZY-LOAD: an importer that uses nothing of a module reads
// none of its declarations. The classes with bases a module (or PCH)
// defines, kept for an on_derived attached later (spec 15.3), are read only
// when one is attached (decorator-specializations-ast-file.cpp: it still
// reaches them). -print-stats counts only what was read.
// CHECK: {{^  [0-9]{1,3}/[0-9]+ declarations read}}

//--- m.cppm
module;
#include <vector>
#include <string>
export module m;
export struct Base { int b; };
export struct Derived : Base { int d; };
export struct Derived2 : Derived { std::vector<std::string> v; };
//--- h.h
#include <vector>
#include <string>
struct Base { int b; };
struct Derived : Base { int d; };
struct Derived2 : Derived { std::vector<std::string> v; };
//--- empty.cpp
// expected-no-diagnostics
import m;
//--- empty-pch.cpp
// expected-no-diagnostics
