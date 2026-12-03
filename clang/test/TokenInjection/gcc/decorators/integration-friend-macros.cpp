// Converted from gcc/testsuite/g++.dg/decorators/integration-friend-macros.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fproc-macro -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// Integration (decorators-3 with the mainline design round 2026-12-02 e;
// ported to set_body, open-entity): the new body that a decorator gives a
// specialization of a member function template is parsed in its class and
// uses that class's friend macros (a raw-token macro at namespace scope
// befriended by the class, and a hidden-friend expression macro declared
// `= default`), also in a class template

#include <meta>

using namespace std::meta;
using seq = token_sequence;

namespace mac {
  consteval seq base_plus(seq r, seq a) { return ^^{ ((\(r)).base + (\(a))) }; }
}

// The new body calls the class's macros through *this.
consteval decorator_result use_macros(info f)
{
  set_body(f, ^^{ { return (*this).base_plus!(x) + (*this).twice!(); } });
  return keep();
}
consteval decorator_result use_raw(info f)
{
  set_body(f, ^^{ { return (*this).base_plus!(x) * 2; } });
  return keep();
}

struct Calc {
  int base = 10;
  friend consteval seq mac::base_plus(seq, seq);
  static consteval seq twice_impl(seq r, seq) { return ^^{ ((\(r)).base * 2) }; }
  [[=std::meta::macro_expr(^^twice_impl)]] friend decltype(auto) twice(const Calc&) = default;

  template <class T>
  @use_macros T add(T x) const { return x; }
};

template <class U>
struct Holder {
  U base;
  friend consteval seq mac::base_plus(seq, seq);

  template <class T>
  @use_raw T add(T x) const { return x; }
};

int main()
{
  Calc c;
  if (c.add(1) != 31 || c.add(2L) != 32) __builtin_abort();
  Holder<int> h{5};
  if (h.add(1) != 12) __builtin_abort();
}
