// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-pack-args.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// With -fexperimental-macro-support: the body is read at the instantiation, and a
// typed call on the elements of a pack being expanded waits as one operand
// (3a.2); by default such a call is ill-formed (restrictive 3a.5, P3294
// bb3efe0: spec/restrictive-operators-only-wait.cpp).
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-macro-support %s -o %t
// RUN: %t
// Pack arguments of dependent expression-macro calls (spec 3.7; user decision
// 2026-12-02: "after instantiation everything is a concrete entity; use
// entities, not text").  A call whose dependent argument meets a parameter
// that takes its type into account (here a constrained 'auto', spec 3.7,
// 387f79e) is a dependent expression; at the instantiation its arguments
// are substituted, a pack expansion gives one argument per element, the
// declaration is selected with them, and `args` is assembled from them: one
// pre-parsed element per argument, separated by commas.
// source_text_of(args) throws for such a sequence; display_string_of shows
// the elements.  With an unconstrained 'auto' the call would be expanded at
// the definition with the tokens as written.

#include <meta>
#include <gtl/tokens>
#include <string_view>

using seq = std::meta::token_sequence;
template <class T> concept any_type = true;

// The example of KNOWN_ISSUES 223.
template <class... Ts> constexpr int cnt_helper(Ts...) { return sizeof...(Ts); }
consteval seq cnt_impl(seq, seq args) { return ^^{ ::cnt_helper(\(args)) }; }
consteval cnt!(any_type auto&&...) = cnt_impl;

template <class... Ts> int f(Ts... ts) { return cnt!(ts...); }

// Pack and non-pack arguments.
template <class... Ts> int mixed(Ts... ts) { return cnt!(1, ts..., 2); }

// A fold built by the macro from the pieces of args, each used twice:
// 0 + (E1) * (E1) + (E2) * (E2) ...
consteval seq sumsq_impl(seq, seq args) {
  seq r = ^^{ 0 };
  for (seq a : gtl::split_commas(args))
    r = ^^{ \(r) + (\(a)) * (\(a)) };
  return r;
}
consteval sumsq!(any_type auto&&...) = sumsq_impl;
template <class... Ts> int sq(Ts... ts) { return sumsq!(ts...); }
template <class... Ts> int sq2(Ts... ts) { return sumsq!((ts * 2)...); }

// Selection that depends on the element types.
consteval seq ints_impl(seq, seq) { return ^^{ 100 }; }
consteval seq dbls_impl(seq, seq) { return ^^{ 200 }; }
consteval pick!(int, int) = ints_impl;
consteval pick!(double, double) = dbls_impl;
template <class... Ts> int which(Ts... ts) { return pick!(ts...); }

// The assembled sequence: source_text_of throws, display_string_of shows
// the elements.
consteval seq text_impl(seq, seq args) {
  try { (void) source_text_of(args); } catch (std::meta::exception&) {
    return ^^{ \(std::meta::str_lit(display_string_of(args))) };
  }
  return ^^{ "no throw" };
}
consteval text!(any_type auto&&...) = text_impl;
template <class... Ts> std::string_view txt(Ts... ts) { return text!(ts...); }

// A raw receiver macro ('this auto&&') on a pack: expanded at the definition,
// inside the fold, as ordinary template code.
struct A { int v; };
consteval seq dbl(seq r, seq) { return ^^{ ((\(r)).v + (\(r)).v) }; } consteval dbl!(this auto&&, ...) = dbl;
template <class... Ts> int recv(Ts... ts) { return ((ts).dbl!() + ...); }

// After a receiver call that is expanded at the definition (nothing waits).
consteval seq same(seq r, seq) { return ^^{ (\(r)) }; } consteval same!(this auto&&, ...) = same;
template <class T, class... Ts> int region(T t, Ts... ts) {
  auto u = t.same!();
  return u.v + cnt!(ts...) + sumsq!(ts...);
}

// An operator macro whose operands name a pack: the operands are the
// elements; and a raw-token receiver macro on a pack.
struct V { int v; };
consteval seq vadd_impl(seq r, seq a) { return ^^{ (\(r)).v + (\(a)).v }; }
consteval operator+(V, V) = vadd_impl;
template <class... Ts> int opk(Ts... ts) {
  return cnt_helper((ts + V{1})...) * 100 + (0 + ... + (ts + V{1}));
}
template <class T, class... Ts> int opk_region(T t, Ts... ts) {
  auto u = t.same!();
  return u.v + (0 + ... + (ts + V{1}));
}
template <class T, class... Ts> int recv_region(T t, Ts... ts) {
  auto u = t.same!();
  return u.v + ((ts).dbl!() + ...);
}

int main() {
  if (opk(V{1}, V{2}) != 205) __builtin_abort();
  if (opk_region(A{10}, V{1}, V{2}) != 15) __builtin_abort();
  if (recv_region(A{10}, A{1}, A{2}) != 16) __builtin_abort();
  if (recv(A{1}, A{2}) != 6) __builtin_abort();
  if (f(1, 2.0, 'c') != 3) __builtin_abort();
  if (f() != 0) __builtin_abort();
  if (mixed(1, 2.0, 'c') != 5) __builtin_abort();
  if (sq(1, 2, 3) != 14 || sq2(1, 2) != 20) __builtin_abort();
  if (which(1, 2) != 100 || which(1.0, 2.0) != 200) __builtin_abort();
  std::string_view s = txt(1, 2);
  if (s.find("ts#0") == s.npos || s.find("ts#1") == s.npos) __builtin_abort();
  if (region(A{10}, 1, 2) != 10 + 2 + 5) __builtin_abort();
}
