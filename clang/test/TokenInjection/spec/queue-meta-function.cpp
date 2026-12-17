// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// recon/spec/behavior.md 15.3: queue_meta_function(r, ^^fn) applies fn to r
// when the consteval block ends, r counting as complete.

#include <meta>
#include <unordered_set>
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

// A hook for a moment that has passed runs at once (8.1).
namespace third { struct C { int x; }; }
consteval void late(info c) { queue_injection(c, ^^{ static constexpr int z = 3; }); }
consteval decorator_result cc(info) { return on_class_completing(^^late); }
consteval { queue_meta_function(^^third::C, ^^cc); }
static_assert(third::C::z == 3);

// On a template: on_substitution runs for each specialization, also for those
// formed before the call.
namespace third { template <class T> struct Box { T v; }; }
consteval void mk_hash(info spec) {
  queue_injection(^^::, ^^{
    template <> struct std::hash<\(spec)> {
      constexpr std::size_t operator()(const \(spec) &b) const { return b.v; }
    };
  });
}
consteval decorator_result hashable(info) { return on_substitution(^^mk_hash); }
third::Box<long> early;                                  // formed before anything was attached
consteval { queue_meta_function(^^third::Box, ^^hashable); }
static_assert(std::hash<third::Box<long>>{}({4}) == 4);
static_assert(std::hash<third::Box<int>>{}({5}) == 5);

// Only the "Allowed" column of 15.1.
namespace third { struct G { int x; }; }
consteval decorator_result grow(info) { return add_members(^^{ int extra; }); }
consteval { queue_meta_function(^^third::G, ^^grow); }   // expected-error {{cannot add a non-static data member to the complete class}}

consteval decorator_result rep(info) { return replace(^^{ struct G { }; }); }
namespace third { struct H { }; }
consteval { queue_meta_function(^^third::H, ^^rep); }    // expected-error {{a metafunction applied with 'queue_meta_function' cannot return 'replace': the entity is settled}}

// Not in a consteval block: no effects allowed.
constexpr int bad = (queue_meta_function(^^third::F, ^^with_tag), 0);   // expected-error {{must be initialized by a constant expression}}

// A token decorator brought in with `then` receives the tokens of the
// declaration as it is now (13.2).
namespace third { struct T1 { int x; }; }
consteval decorator_result see(token_sequence d) {
  token_sequence v = d == ^^{ struct T1 { int x; }; } ? ^^{ 1 } : ^^{ 0 };
  return add_members(^^{ static constexpr int seen = \(v); });
}
consteval decorator_result th(info) { return then(^^see); }
consteval { queue_meta_function(^^third::T1, ^^th); }
static_assert(third::T1::seen == 1);

// Also when the class is still open: applied, under the same limit.
struct O {
  consteval { queue_meta_function(^^O, ^^with_tag); }    // O::tag
  consteval { queue_meta_function(^^O, ^^grow); }        // expected-error {{cannot add a non-static data member to 'O' from a metafunction applied with 'queue_meta_function'}}
};
static_assert(O::tag[0] == 'O');

// add_members on a class template: template code, also for the
// specializations instantiated before the call.
consteval decorator_result st(info) { return add_members(^^{ static constexpr int s = 1; }); }
template <class T> struct T2 { };
T2<int> t2;                                              // instantiated before
consteval { queue_meta_function(^^T2, ^^st); }
static_assert(T2<long>::s == 1 && T2<int>::s == 1);

// discard is an error, as replace.
consteval decorator_result dis(info) { return discard(); }
namespace third { struct D { }; }
consteval { queue_meta_function(^^third::D, ^^dis); }    // expected-error {{a metafunction applied with 'queue_meta_function' cannot return 'discard': the entity is settled}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
