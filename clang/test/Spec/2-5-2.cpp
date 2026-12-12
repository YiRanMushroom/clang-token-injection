// recon/spec/behavior.md 2.5, example 2: injected tokens may not contain module or import declarations; export is an ordinary declaration.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note import.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile lib.cppm -o lib.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -fmodule-file=lib=lib.pcm user.cpp -Xclang -verify

//--- import.cpp
#include <meta>
using namespace std::meta;
consteval { queue_injection(^^{ import std; }); }      // expected-error {{}}

//--- lib.cppm
module;
#include <meta>
export module lib;
using namespace std::meta;
consteval { queue_injection(^^{ export int api(); }); }   // OK in a module interface unit: api is exported
static_assert(is_exported(^^api));

//--- user.cpp
// expected-no-diagnostics
import lib;
int use = api();
