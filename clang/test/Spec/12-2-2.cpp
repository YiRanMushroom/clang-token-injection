// recon/spec/behavior.md 12.2, example 2: nothing happens for a specialization that is not instantiated.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <string_view>
#include <type_traits>
using namespace std::meta;

consteval bool declared(std::string_view name) {
  for (info m : members_of(^^::, access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == name)
      return true;
  return false;
}

consteval decorator_result out(info c) { return define_outside(^^{ void reg(\(c)*); }); }
template <class T> @out struct R { };

R<int>* p;                           // nothing: R<int> is not instantiated
static_assert(!declared("reg"));
R<int> r;                            // ::reg(R<int>*) is declared now
static_assert(declared("reg"));
static_assert(std::is_same_v<decltype(&::reg), void (*)(R<int>*)>);
void use() { ::reg(p); }
