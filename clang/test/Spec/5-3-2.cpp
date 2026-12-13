// recon/spec/behavior.md 5.3, example 2: given the reflection of an imported
// module, add_module_export exports the module, as `export import` does.

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} --precompile ab.cppm -o ab.pcm
// RUN: %{cc} --precompile -fmodule-file=a.b=ab.pcm lib.cppm -o lib.pcm
// RUN: %{cc} --precompile -fmodule-file=a.b=ab.pcm plain.cppm -o plain.pcm
// RUN: %{cc} -fsyntax-only -Xclang -verify -fmodule-file=a.b=ab.pcm -fmodule-file=lib=lib.pcm \
// RUN:   -fmodule-file=plain=plain.pcm user.cpp

//--- ab.cppm
export module a.b;
export int in_ab();

//--- lib.cppm
module;
#include <meta>
using namespace std::meta;
export module lib;
import a.b;
consteval { add_module_export(reflect_module!(a.b)); }     // as if:  export import a.b;

//--- plain.cppm
export module plain;
import a.b;

//--- user.cpp
import plain;
int n = in_ab();      // expected-error {{declaration of 'in_ab' must be imported from module 'a.b' before it is required}}
// expected-note@*:* 0+ {{}}
import lib;
int m = in_ab();      // OK: a.b comes through lib
