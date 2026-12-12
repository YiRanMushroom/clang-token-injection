// recon/spec/behavior.md 2.7, example 1: is_well_formed is declared in <meta>.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

// namespace std::meta {
//   consteval bool is_well_formed(token_sequence tokens);    // from <meta>
// }
consteval {
  bool r = std::meta::is_well_formed(std::meta::token_sequence{});
  if (!r) throw 1;
}
static_assert(__is_same(decltype(std::meta::is_well_formed(std::meta::token_sequence{})), bool));
