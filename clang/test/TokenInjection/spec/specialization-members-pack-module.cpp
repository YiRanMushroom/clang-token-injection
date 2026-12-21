// Members that name the pack, given to a specialization instantiated in a
// module interface (read as template code into a copy of the pattern): an
// importer uses them, and instantiates the default member initializer of one
// of them and a member function body.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile packs.cppm -o packs.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -fmodule-file=packs=packs.pcm use.cpp

//--- packs.cppm
module;
#include <meta>
export module packs;
using namespace std::meta;
consteval decorator_result add_packed(info) {
  return add_members(^^{
    int n = int(sizeof...(Ts)) + base;
    constexpr int total() const { return n + (int(sizeof(Ts)) + ... + 0); }
  });
}
export template <class... Ts> @add_packed struct D { int base = 10; };
// Instantiated here: the importer finds its members in the module.
export constexpr int sized = sizeof(D<int, char>);

//--- use.cpp
// expected-no-diagnostics
import packs;
constexpr int use() { D<int, char> d; return d.total(); }
static_assert(use() == 12 + 5);
static_assert(sized == sizeof(D<int, char>));
