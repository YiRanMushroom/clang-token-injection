// recon/spec/behavior.md 15.3, examples 5 and 7: on a template, the applied
// metafunction may attach on_substitution; it runs for each specialization,
// also for those formed before the call.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

#include <meta>
#include <unordered_set>
using namespace std::meta;

namespace third { template <class T> struct Box { T v; bool operator==(const Box&) const = default; }; }

consteval void mk_hash(info spec) { /* injects:  template <> struct std::hash<spec> { ... }; */
  queue_injection(^^::, ^^{
    template <> struct std::hash<\(spec)> {
      std::size_t operator()(const \(spec) &b) const { return std::hash<decltype(b.v)>{}(b.v); }
    };
  });
}
consteval decorator_result hashable(info) { return on_substitution(^^mk_hash); }

third::Box<long> early;                                  // formed before anything was attached
consteval { queue_meta_function(^^third::Box, ^^hashable); }     // mk_hash(^^third::Box<long>) runs here
std::unordered_set<third::Box<int>> s;                   // OK: mk_hash(^^third::Box<int>) ran
std::unordered_set<third::Box<long>> l;
std::size_t use() { s.insert({1}); l.insert({2}); return s.size() + l.size(); }
