// recon/spec/behavior.md 5.2, examples 1 and 2: the reflection of a module;
// its name is what display_string_of gives, identifier_of throws.

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} --precompile ab.cppm -o ab.pcm
// RUN: %{cc} --precompile cd.cppm -o cd.pcm
// RUN: %{cc} -fsyntax-only -Xclang -verify -fmodule-file=a.b=ab.pcm -fmodule-file=c.d=cd.pcm user.cpp
// RUN: %{cc} -fsyntax-only -Xclang -verify -fmodule-file=a.b=ab.pcm unit.cppm

//--- ab.cppm
export module a.b;
export int in_ab();

//--- cd.cppm
export module c.d;

//--- user.cpp
#include <meta>
using namespace std::meta;
import a.b;
import c.d;
constexpr auto r = reflect_module!(a.b);     // OK: the reflection of module a.b
constexpr auto q = reflect_module!(x.y);     // expected-error {{expansion of macro 'reflect_module!' is not a constant expression}}
// expected-note@*:* 0+ {{}}

constexpr auto here = current_module();      // the module this translation unit belongs to;
                                             //   the null reflection outside a module unit
static_assert(here == info{});

static_assert(display_string_of(r) == "a.b");

// A module reflection can be compared.
static_assert(r == reflect_module!(a.b));
static_assert(r != reflect_module!(c.d));
constexpr auto n = identifier_of(r);         // expected-error {{must be initialized by a constant expression}}

//--- unit.cppm
// expected-no-diagnostics
module;
#include <meta>
export module e.f;
import a.b;
using namespace std::meta;
constexpr auto here = current_module();
static_assert(here != info{});
static_assert(display_string_of(here) == "e.f");
static_assert(here != reflect_module!(a.b));
