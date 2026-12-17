// Nit p1_recv_dots_dep (restrictive 3a.5): a call on a dependent receiver
// chooses among the macros visible at the definition; with none, there is
// no macro (not "choosing the macro needs a type"). With the option the body
// is read at the instantiation, where the macro is found.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify=def %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify=perm -DPERM %s
// perm-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
template <class T> constexpr int dump(T t) { return t.showd!(); }
// def-error@-1 {{there is no macro 'showd!'}}
namespace geo {
  struct Pt3 { int x; };
  consteval seq sd(seq r, seq) { return ^^{ (\(r)).x }; }
  consteval showd!(this ...) = sd;
}
#ifdef PERM
static_assert(dump(geo::Pt3{5}) == 5);
#endif
