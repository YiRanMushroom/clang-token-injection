// recon/spec/behavior.md 4.4: during a native call, native code asks the
// compiler with the names of std::meta, in std::meta::native. Reflections
// cross as handles valid during the call; native::exception leaving the
// native function is thrown at the call as a std::meta::exception.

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
#include <unordered_set>
#include <vector>
export module gen;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

using namespace std::meta::native;

export namespace gen {
// A reflection as a parameter.
@impl std::string return_of(info f) {
  return display_string_of(return_type_of(f));
}
// Ranges, text, access contexts.
@impl std::string members_csv(info t) {
  std::string out;
  for (info m : nonstatic_data_members_of(t, access_context::unchecked()))
    out += identifier_of(m) + ",";
  return out;
}
@impl std::string public_csv(info t) {
  std::string out;
  for (info m : nonstatic_data_members_of(t, access_context::current()))
    out += identifier_of(m) + ",";
  return out;
}
// Handles compare equal for the same reflection; hashable.
@impl bool same_type(info a, info b) {
  std::unordered_set<info> s{type_of(a)};
  return s.count(type_of(b)) == 1 && type_of(a) == type_of(b);
}
// Equal types spelled differently are equal handles, hash alike, and each
// keeps its spelling.
@impl std::string spellings(info f) {
  std::vector<info> ps = parameters_of(f);
  std::unordered_set<info> first{type_of(ps[0])};
  std::string out;
  for (info p : ps)
    out += display_string_of(type_of(p)) +
           (first.count(type_of(p)) && type_of(p) == type_of(ps[0]) ? "=" : "!") + ",";
  return out;
}
@impl std::size_t size(info t) { return size_of(t); }
@impl bool is_null(info r) { return r == info{}; }
// A query that fails throws native::exception in native code.
@impl std::string no_name(info t) {
  try {
    return identifier_of(t);
  } catch (const exception &e) {
    return std::string("caught");
  }
}
// native::exception leaving the native function.
@impl int refuse(info t) { throw exception("refused " + display_string_of(t), t); }
// A reflection obtained by native code is returned: read at the call.
@impl info first_member(info t) {
  return nonstatic_data_members_of(t, access_context::unchecked())[0];
}
@impl info substituted(info tmpl, info arg) {
  return substitute(tmpl, std::vector<info>{arg});
}
// extract<T> for a T that crosses; lookup as at the call.
@impl int value_of(info v) { return extract<int>(v); }
@impl info find(info scope, std::string name) { return lookup(scope, name); }
// depends_on returns the path it recorded, made absolute (4.4).
@impl std::string dep(std::string p) { return depends_on(p); }
} // namespace gen

//--- main.cpp
// expected-no-diagnostics
#include <meta>
#include <string>
#include <vector>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace gen {
@nc consteval std::string return_of(std::meta::info);
@nc consteval std::string members_csv(std::meta::info);
@nc consteval std::string public_csv(std::meta::info);
@nc consteval bool same_type(std::meta::info, std::meta::info);
@nc consteval std::string spellings(std::meta::info);
@nc consteval std::size_t size(std::meta::info);
@nc consteval bool is_null(std::meta::info);
@nc consteval std::string no_name(std::meta::info);
@nc consteval int refuse(std::meta::info);
@nc consteval std::meta::info first_member(std::meta::info);
@nc consteval std::meta::info substituted(std::meta::info, std::meta::info);
@nc consteval int value_of(std::meta::info);
@nc consteval std::meta::info find(std::meta::info, std::string);
@nc consteval std::string dep(std::string);
} // namespace gen

double area(int);
struct Row { int id; std::string name; private: long secret; };
template <class T> struct Box { T v; };

static_assert(gen::return_of(^^area) == "double");
static_assert(gen::members_csv(^^Row) == "id,name,secret,");
static_assert(gen::public_csv(^^Row) == "id,name,");
static_assert(gen::same_type(^^Row::id, ^^Row::id));
static_assert(!gen::same_type(^^Row::id, ^^Row::name));
using host_size = unsigned long long;
using dev_size = unsigned long long;
void sizes(host_size *, dev_size *, unsigned long long *, int *);
static_assert(gen::spellings(^^sizes) ==
              "host_size *=,dev_size *=,unsigned long long *=,int *!,");
static_assert(gen::size(^^int) == sizeof(int));
static_assert(gen::is_null(std::meta::info{}));
static_assert(!gen::is_null(^^int));
static_assert(gen::no_name(^^int) == "caught");
static_assert(gen::first_member(^^Row) == ^^Row::id);
static_assert(gen::substituted(^^Box, ^^int) == ^^Box<int>);
constexpr int answer = 42;
static_assert(gen::value_of(^^answer) == 42);
static_assert(gen::find(^^::, "Row") == ^^Row);
static_assert(gen::find(^^::, "Nope") == std::meta::info{});
static_assert(gen::dep("sub/../d.txt").ends_with("/d.txt") &&
              gen::dep("sub/../d.txt").starts_with("/") &&
              gen::dep("sub/../d.txt") == std::meta::depends_on("d.txt"));

consteval bool refused() {
  try {
    gen::refuse(^^Row);
  } catch (const std::meta::exception &e) {
    return std::string_view(e.what()) == "refused Row" && e.from() == ^^Row;
  }
  return false;
}
static_assert(refused());
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile gen.cppm -o gen.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c gen.pcm -o gen.o
// RUN: %clangxx %{cxx-stdlib} -shared gen.o -o libgen%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
