// Converted from gcc/testsuite/g++.dg/token-injection/macro-decl-syntax.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Round 3 (user decision 2026-12-02): the declaration of an expression
// macro is written like its call:
//   template-head(opt) friend(opt) consteval name!(parameter-list) = impl;
// The parameter list serves overload resolution only; `this` before the
// first parameter makes a receiver macro, called as obj.name!(...);
// otherwise it is called as name!(a, b).  No return type.  impl receives
// the tokens.  ^^name is the reflection of impl.

#include <meta>
#include <string_view>
using seq = std::meta::token_sequence;

consteval seq first_impl(seq, seq a) { return ^^{ (\(std::meta::split_commas(a)[0])) }; }
consteval seq neg_impl(seq, seq a) { return ^^{ (-(\(a))) }; }
consteval seq dneg_impl(seq, seq a) { return ^^{ (-2.0 * (\(a))) }; }
consteval seq len_impl(seq r, seq a) { return ^^{ ((\(r)).n + ::std::string_view(\(a)).size()) }; }
consteval seq getn_impl(seq r, seq) { return ^^{ (\(r)).n }; }
consteval seq argc_impl(seq, seq a) { return ^^{ \(std::meta::reflect_constant(int(std::meta::split_commas(a).size()))) }; }

// Namespace scope; overloads; abbreviated template.
consteval first!(auto&& a, auto&& b) = first_impl;
consteval neg!(int) = neg_impl;
consteval neg!(double) = dneg_impl;
template <class... Ts> consteval argc!(Ts&&...) = argc_impl;

// Class scope: a receiver macro is a friend of the class (written or not).
struct Logger {
  int n = 1;
  consteval log!(this const Logger& self, std::string_view msg) = len_impl;
  friend consteval getn!(this const Logger&) = getn_impl;
};

// A plain macro at class scope is a friend too; it is called as
// Logger2::make!(...) (the friend macros of a class, round 3) or found by
// argument-dependent lookup.
consteval seq make_impl(seq, seq a) { return ^^{ Logger2{\(a)} }; }
struct Logger2 {
  int n;
  consteval make!(int) = make_impl;
};

// The reflection of a macro is that of its implementation.
constexpr std::meta::info R = ^^first;
static_assert(R == ^^first_impl);

int main() {
  if (first!(3, 4) != 3) return 1;
  if (neg!(2) != -2 || neg!(1.5) != -3.0) return 2;
  if (argc!(1, 2, 3) != 3) return 3;
  Logger l;
  if (l.log!("abc") != 4) return 4;
  if (l.getn!() != 1) return 5;
  if (Logger2::make!(7).n != 7) return 6;
  // Through the reflection: called on the tokens as a raw-token macro.
  if ([:R:]!(5, 6) != 5) return 7;
  if (l.[:^^getn_impl:]!() != 1) return 8;
  return 0;
}
