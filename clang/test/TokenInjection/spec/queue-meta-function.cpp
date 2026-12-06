// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// recon/spec/behavior.md 15.3: queue_meta_function(r, ^^fn) applies fn to r
// when the consteval block ends, r counting as complete.
// (on_substitution on a template: with chapter 12.3.)

#include <meta>
using namespace std::meta;

namespace third { struct F { int x; }; }                 // complete; not ours to change

consteval decorator_result with_tag(info c) {
  return add_members(^^{ static constexpr const char* tag = \(str_lit(identifier_of(c))); });
}
consteval { queue_meta_function(^^third::F, ^^with_tag); }
static_assert(third::F::tag[0] == 'F');                  // applied when the block ended

// Several on the same entity, each adding to what is there.
consteval decorator_result with_two(info) { return add_members(^^{ static constexpr int two = 2; }); }
consteval {
  queue_meta_function(^^third::F, ^^with_two);
}
static_assert(third::F::two == 2 && third::F::tag[0] == 'F');

// From a decorator.
namespace third { struct K { }; }
consteval decorator_result tags_k(info) {
  queue_meta_function(^^third::K, ^^with_tag);
  return keep();
}
@tags_k int marker;
static_assert(third::K::tag[0] == 'K');

// Only the "Allowed" column of 15.1.
namespace third { struct G { int x; }; }
consteval decorator_result grow(info) { return add_members(^^{ int extra; }); }
consteval { queue_meta_function(^^third::G, ^^grow); }   // expected-error {{cannot add a non-static data member to the complete class}}

consteval decorator_result rep(info) { return replace(^^{ struct G { }; }); }
namespace third { struct H { }; }
consteval { queue_meta_function(^^third::H, ^^rep); }    // expected-error {{}}

// Not in a consteval block: no effects allowed.
constexpr int bad = (queue_meta_function(^^third::F, ^^with_tag), 0);   // expected-error {{must be initialized by a constant expression}}
