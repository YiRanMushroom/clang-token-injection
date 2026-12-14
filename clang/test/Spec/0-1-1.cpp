// recon/spec/behavior.md 0.1, example 1: a written type is evaluated first, and the expanded result goes back; a `...` argument is not looked at; each macro call runs once where it stands; a call an outer result holds twice is two calls (P3294 f9fbac1).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using seq = std::meta::token_sequence;
// Added: the implementations, which check what they receive.
// show!(id!(x)): show!(int); id!(x) runs first, where written; show_int receives its expansion.
consteval seq idf(seq, seq a) { return ^^{ (\(a)) }; }
consteval id!(int) = idf;
consteval seq show_int(seq, seq a) {
  if (a != ^^{ (x) }) throw std::meta::exception(u8"show_int got the call, not its expansion", ^^show_int);
  return ^^{ 100 + \(a) };
}
consteval show!(int) = show_int;
constexpr int x = 1;
static_assert(show!(id!(x)) == 101);
// wrap!(peek!()): wrap! runs first; peek! runs in its result and sees `+`.
consteval seq peek_impl(seq, seq) {
  auto t = std::meta::token_at(std::meta::current_input());
  return t.is_empty() ? ^^{ 2.0 } : t.is(")") ? ^^{ 1 } : ^^{ 'c' };
}
consteval peek!(...) = peek_impl;
consteval seq plus0(seq, seq a) { return ^^{ \(a) + 0 }; }
consteval wrap!(...) = plus0;
static_assert(wrap!(peek!()) == 'c' + 0);
// twice!(id!(1)): twice!(...) returns \(a) * \(a): two calls of id!, each run where it is
// read (added: the second run defines counter::ran again).
namespace counter {}
consteval seq id_once(seq, seq a) {
  queue_injection(^^counter, ^^{ int ran = 1; }); // expected-error@39 {{redefinition of 'ran'}}
  return ^^{ (\(a)) };
}
consteval idc!(int) = id_once;
consteval seq twice_impl(seq, seq a) { return ^^{ (\(a)) * (\(a)) }; }
consteval twice!(...) = twice_impl;
static_assert(twice!(idc!(3)) == 9);
