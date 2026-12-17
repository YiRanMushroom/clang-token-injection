// recon/spec/behavior.md 4.4: in native code, access_context::current() is
// the scope of the call: in a consteval function, that function, so a name
// looked up there finds what the function declared before the call (a local
// class), and not what it declares after it.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile gen.cppm -o gen.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c gen.pcm -o gen.o
// RUN: %clangxx %{cxx-stdlib} -shared gen.o -o libgen%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp

//--- gen.cppm
module;
#include <meta>
#include <string>
export module gen;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}
using namespace std::meta::native;

export namespace gen {
@impl std::string scope_name() {
  return display_string_of(access_context::current().scope());
}
@impl std::string fields_csv(std::string n) {
  auto here = access_context::current();
  info t = lookup(here.scope(), n);
  if (t == info{})
    throw exception("no type " + n, here.scope());
  std::string out;
  for (info m : nonstatic_data_members_of(t, here))
    out += identifier_of(m) + ",";
  return out;
}
} // namespace gen

//--- main.cpp
// expected-no-diagnostics
#include <meta>
#include <string>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}
namespace gen {
@nc consteval std::string scope_name();
@nc consteval std::string fields_csv(std::string);
} // namespace gen

struct Row { int id; int name; };
static_assert(gen::fields_csv("Row") == "id,name,");

// The scope is the consteval function that calls.
consteval std::string g() { return gen::scope_name(); }
static_assert(g() == "g");
namespace q {
constexpr std::string_view s = std::define_static_string(gen::scope_name());
static_assert(s == "q");
} // namespace q

// A local class declared before the call is found, and members of the
// function's enclosing scopes too.
consteval std::string f() {
  struct L { int a, b; };
  return gen::fields_csv("L") + gen::fields_csv("Row");
}
static_assert(f() == "a,b,id,name,");

// One declared after the call is not.
consteval bool after() {
  try {
    gen::fields_csv("M");
  } catch (const std::meta::exception &) {
    struct M { int z; };
    return true;
  }
  return false;
}
static_assert(after());
