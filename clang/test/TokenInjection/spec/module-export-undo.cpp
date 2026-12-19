// add_module_export in an is_well_formed trial that fails: the trial's
// effects are undone, also the export of the names a using-declaration
// brings in, so that an importer does not see them.

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} --precompile m.cppm -o m.pcm
// RUN: %{cc} -fmodule-file=m=m.pcm -fsyntax-only -Xclang -verify use.cpp

//--- m.cppm
module;
#include <meta>
export module m;
namespace impl { export constexpr int f(int i) { return i; } }
export namespace api { int g() { return 4; } }
namespace api { using impl::f; }

consteval std::meta::info using_f() {
  for (auto r : std::meta::members_of(^^api,
                                      std::meta::access_context::current()))
    if (std::meta::is_using_declaration(r))
      return r;
  return {};
}
// The trial exports using impl::f, then fails.
consteval {
  if (std::meta::is_well_formed(^^{
        consteval { std::meta::add_module_export(using_f()); throw 1; }
      }))
    throw 0;
}
static_assert(!std::meta::is_exported(using_f()));

//--- use.cpp
import m;
static_assert(impl::f(1) == 1);
int i = api::g();
int j = api::f(1); // expected-error {{}}
// expected-note@* 0+ {{}}
