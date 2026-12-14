// recon/spec/behavior.md 5.5: std.all does not export a reserved name of the
// global namespace (one that starts with _): not a namespace, nor a namespace
// alias. A header the library includes declares both here.

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -isystem %t/inc --precompile %S/../../lib/Headers/gcpp/std.all.cppm -o std.all.pcm
// RUN: %{cc} -fmodule-file=std.all=std.all.pcm -fsyntax-only -Xclang -verify use.cpp

//--- inc/any
#include_next <any>
namespace _lower { inline int x = 1; }
namespace _lower_alias = _lower;
namespace lower_ok { inline int y = 2; }

//--- use.cpp
import std.all;
int a = _lower::x;        // expected-error {{'x' must be declared before it is used}}
int b = _lower_alias::x;  // expected-error {{'_lower_alias' must be declared before it is used}} expected-error {{'x' must be declared before it is used}}
int c = lower_ok::y;
// expected-note@*:* 3 {{declaration here is not visible}}
