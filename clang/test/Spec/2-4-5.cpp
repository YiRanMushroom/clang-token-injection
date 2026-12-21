// recon/spec/behavior.md 2.4, example 5: a block of a class template injects into a namespace when the specialization is instantiated.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <string_view>
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval bool global_has(std::string_view name) {
  for (info m : members_of(^^::, access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == name)
      return true;
  return false;
}
template <class T>
struct Reg {
  consteval { queue_injection(^^::, ^^{ void reg(\(^^T)); }); }
};
Reg<int>* p;                   // nothing: Reg<int> is not instantiated
static_assert(!global_has("reg"));
Reg<int> r;                    // ::reg(int) is declared now
static_assert(global_has("reg"));
static_assert(__is_same(decltype(&reg), void (*)(int)));
