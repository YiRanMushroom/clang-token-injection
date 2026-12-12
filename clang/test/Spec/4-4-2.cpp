// recon/spec/behavior.md 4.4, example 2: native code asks the compiler:
// lookup at the place of the call, members of a class, and an exception
// thrown at the call.

// REQUIRES: cxx-stdlib, plugins
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fmodule-version=native -fnative-machine -c gen.cppm -o gen.n.o -fmodule-output=gen.n.pcm
// RUN: %clangxx %{cxx-stdlib} -fnative-machine -shared gen.n.o -o libgen%pluginext
// RUN: %{cc} -fnative-module-file=gen.n.pcm -fnative-macro-lib=./libgen%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
//--- gen.cppm
native module;
#include <meta>
#include <string>
export native module gen;
// native/gen.cppm
@std::meta::native_consteval_implementation
export std::string fields_csv(std::string type_name) {
  using namespace std::meta::native;
  auto here = access_context::current();
  info t = lookup(here.scope(), type_name);           // what the name means at the call
  if (t == info{}) throw exception("no type " + type_name, here.scope());
  std::string out;
  for (info m : nonstatic_data_members_of(t, here))
    out += identifier_of(m) + ",";
  return out;
}

//--- main.cpp
#include <meta>
#include <string>
// src/main.cpp
struct Row { int id; std::string name; };
@std::meta::native_consteval consteval std::string fields_csv(std::string);
static_assert(fields_csv("Row") == "id,name,");      // OK
constexpr auto e = fields_csv("Nope");               // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{uncaught exception of type 'exception': 'no type Nope'}}
// expected-note@*:* 0+ {{}}
