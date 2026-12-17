// recon/spec/behavior.md 4.4: a query is answered by the compiler directly;
// it evaluates nothing. A native function asking eight times the queries of
// another (identifier_of, size_of, type_of, ==, reflect_constant, extract of
// a scalar) costs the program no more constant evaluations
// (-fconsteval-profile, chapter 19).

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile gen.cppm -o gen.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c gen.pcm -o gen.o
// RUN: %clangxx %{cxx-stdlib} -shared gen.o -o libgen%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=gen.pcm -fnative-macro-lib=./libgen%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp \
// RUN:   -DMEMBERS=1 -fconsteval-profile=one.txt
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=gen.pcm -fnative-macro-lib=./libgen%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp \
// RUN:   -DMEMBERS=8 -fconsteval-profile=eight.txt
// RUN: sed -n 2p one.txt | cut -d, -f1,2 > one.count
// RUN: sed -n 2p eight.txt | cut -d, -f1,2 > eight.count
// RUN: diff one.count eight.count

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
@impl int queries(info t) {
  int n = 0;
  for (info m : nonstatic_data_members_of(t, access_context::unchecked()))
    n += identifier_of(m).size() + size_of(type_of(m)) +
         extract<int>(m == m ? reflect_constant(1) : m);
  return n;
}
} // namespace gen

//--- main.cpp
// expected-no-diagnostics
#include <meta>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}
namespace gen {
@nc consteval int queries(std::meta::info);
}

#if MEMBERS == 1
struct S { int m1; };
#else
struct S { int m1, m2, m3, m4, m5, m6, m7, m8; };
#endif
constexpr int r = gen::queries(^^S);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile gen.cppm -o gen.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c gen.pcm -o gen.o
// RUN: %clangxx %{cxx-stdlib} -shared gen.o -o libgen%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=gen.pcm -fnative-macro-lib=./libgen%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp \
// RUN:   -DMEMBERS=1 -fconsteval-profile=one.txt
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=gen.pcm -fnative-macro-lib=./libgen%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp \
// RUN:   -DMEMBERS=8 -fconsteval-profile=eight.txt
// RUN: sed -n 2p one.txt | cut -d, -f1,2 > one.count
// RUN: sed -n 2p eight.txt | cut -d, -f1,2 > eight.count
// RUN: diff one.count eight.count
