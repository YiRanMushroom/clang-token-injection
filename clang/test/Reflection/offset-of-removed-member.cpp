// A reflection of a data member that discard() removed from the layout names
// a member the class does not have: offset_of throws (spec 11.5).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s

#include <meta>

using std::meta::info;
consteval std::meta::decorator_result dis(info) { return std::meta::discard(); }

struct K {
  @dis int data;
  int y;
  static constexpr info r = ^^data;
};

constexpr bool throws_offset() {
  try { (void)std::meta::offset_of(K::r); } catch (std::meta::exception &) { return true; }
  return false;
}
static_assert(throws_offset());
static_assert(std::meta::offset_of(^^K::y).bytes == 0);   // y is the first member left
static_assert(sizeof(K) == sizeof(int));

constexpr auto o = std::meta::offset_of(K::r);   // expected-error {{reflection unsuitable for offset_of}} \
                                                 // expected-note {{in call to 'offset_of(^^K::data)'}}
