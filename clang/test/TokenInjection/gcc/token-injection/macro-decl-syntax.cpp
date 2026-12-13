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
// the tokens.  A macro cannot be reflected (spec 3.3).

#include <meta>
#include <gtl/tokens>
#include <string_view>
using seq = std::meta::token_sequence;

consteval seq first_impl(seq, seq a) { return ^^{ (\(gtl::split_commas(a)[0])) }; }
consteval seq neg_impl(seq, seq a) { return ^^{ (-(\(a))) }; }
consteval seq dneg_impl(seq, seq a) { return ^^{ (-2.0 * (\(a))) }; }
consteval seq len_impl(seq r, seq a) { return ^^{ ((\(r)).n + ::std::string_view(\(a)).size()) }; }
consteval seq getn_impl(seq r, seq) { return ^^{ (\(r)).n }; }
consteval seq argc_impl(seq, seq a) { return ^^{ \(std::meta::reflect_constant(int(gtl::split_commas(a).size()))) }; }

// Namespace scope; overloads; abbreviated template.
consteval first!(auto&& a, auto&& b) = first_impl;
consteval neg!(int) = neg_impl;
consteval neg!(double) = dneg_impl;
template <class... Ts> consteval argc!(Ts&&...) = argc_impl;

// Class scope: a member macro is named through the class; a friend is found
// through arguments of the class, the receiver included (spec 3.5).
struct Logger {
  int n = 1;
  friend consteval log!(this const Logger& self, std::string_view msg) = len_impl;
  friend consteval getn!(this const Logger&) = getn_impl;
};

// A plain macro at class scope is a member, called as Logger2::make!(...).
consteval seq make_impl(seq, seq a) { return ^^{ Logger2{\(a)} }; }
struct Logger2 {
  int n;
  consteval make!(int) = make_impl;
};

int main() {
  if (first!(3, 4) != 3) return 1;
  if (neg!(2) != -2 || neg!(1.5) != -3.0) return 2;
  if (argc!(1, 2, 3) != 3) return 3;
  Logger l;
  if (l.log!("abc") != 4) return 4;
  if (l.getn!() != 1) return 5;
  if (Logger2::make!(7).n != 7) return 6;
  return 0;
}
