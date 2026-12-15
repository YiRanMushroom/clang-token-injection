// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// Spec 3a.2 (-fexperimental-macro-support), packs: a pack expansion that
// holds a macro call is expanded first, and each element's copy of the
// pattern is read on its own, with that element's type known, a macro call
// in it read in place (it may expand to anything: a type, two template
// arguments, part of an expression); in a function body, in a member list
// and base clause, and in the parts read late outside them (a variable
// template's initializer, a default argument, a noexcept specifier). A part
// whose tokens are all in brackets pairs them as written.
#include <meta>
#include <tuple>
#include <type_traits>
using seq = std::meta::token_sequence;
consteval seq si(seq, seq) { return ^^{ 1 }; }
consteval seq sd(seq, seq) { return ^^{ 2 }; }
consteval show!(int) = si;
consteval show!(double) = sd;
constexpr int sum(auto... a) { return (a + ... + 0); }

// The spec's example, as a fold in a function body.
template <class... Ts> constexpr int g(Ts... ts) { return (show!(ts) + ... + 0); }
static_assert(g(1, 2.5) == 3 && g(2.5, 2.5, 1) == 5);
template <class... Ts> constexpr int h(Ts... ts) {
  int s = 0;
  ((s = s * 10 + show!(ts)), ...);
  return s;
}
static_assert(h(1, 2.5, 1) == 121);

// A variable template's initializer: a fold, a call's arguments.
template <class... Ts> constexpr int fold = (show!(Ts{}) * ... * 1);
static_assert(fold<double, double, int> == 4);
template <class... Ts> constexpr int unary = (show!(Ts{}) + ...);
static_assert(unary<double, int> == 3);
template <class... Ts> constexpr int args = sum(show!(Ts{})...);
static_assert(args<double, int, double> == 5);

// A default argument and a noexcept specifier.
template <class... Ts> constexpr int dflt(int x = (show!(Ts{}) + ... + 0)) { return x; }
static_assert(dflt<int, double>() == 3);
template <class... Ts> void ne() noexcept(((show!(Ts{}) == 1) && ...)) {}
static_assert(noexcept(ne<int, int>()) && !noexcept(ne<int, double>()));

// A static data member of a class whose member list is read late.
template <class... Ts> struct P { static constexpr int v = (show!(Ts{}) + ... + 0); };
static_assert(P<double, int>::v == 3);

// A generic lambda's own pack.
template <class... Ts> constexpr int lam(Ts... ts) {
  return [](auto... xs) { return (show!(xs) * ... * 1); }(ts...);
}
static_assert(lam(2.5, 2.5, 1) == 4);

// Parts all in brackets, without a pack.
template <class T> constexpr int paren = (show!(T{}));
static_assert(paren<double> == 2);
template <class T> constexpr int paren2 = (1 * show!(T{}));
static_assert(paren2<double> == 2);

// A macro call in a type position of the pattern.
consteval seq ti(seq, seq) { return ^^{ int }; }
consteval seq tl(seq, seq) { return ^^{ long long }; }
consteval typ!(int) = ti;
consteval typ!(long) = tl;
template <class... Ts> constexpr bool body(Ts... ts) {
  std::tuple<typ!(ts)...> t;
  return std::is_same_v<decltype(t), std::tuple<int, long long>>;
}
static_assert(body(1, 1L));
template <class... Ts> struct A { using type = std::tuple<typ!(Ts{})...>; };
static_assert(std::is_same_v<A<int, long>::type, std::tuple<int, long long>>);
template <class... Ts> struct M { std::tuple<typ!(Ts{})...> t; };
static_assert(sizeof(M<long, long>) == 16);
template <class T> struct B {};
template <class... Ts> struct D : B<typ!(Ts{})>... {};
static_assert(std::is_base_of_v<B<int>, D<int, long>> &&
              std::is_base_of_v<B<long long>, D<int, long>>);
// The pattern of a cast, of sizeof, a macro call that expands to two
// template arguments, and one that expands to part of an expression.
consteval seq pair_impl(seq, seq) { return ^^{ int, long }; }
consteval pair!(int) = pair_impl;
consteval seq tens_impl(seq, seq a) { return ^^{ \(a) * 10 + }; }
consteval tens!(int) = tens_impl;
template <class... Ts> constexpr long cast(Ts... ts) {
  return (static_cast<typ!(ts)>(ts) + ... + 0);
}
static_assert(cast(1, 2L) == 3);
template <class... Ts> constexpr int sizes(Ts... ts) { return (sizeof(typ!(ts)) + ...); }
static_assert(sizes(1, 1L) == 12);
template <class A, class B> constexpr int two() { return sizeof(A) + sizeof(B); }
template <class... Ts> constexpr int pairs(Ts... ts) { return (two<pair!(ts)>() + ...); }
static_assert(pairs(1, 2) == 24);
template <class... Ts> constexpr int parts(Ts... ts) { return (tens!(ts) 1 + ...); }
static_assert(parts(1, 2) == 32);
// A left fold, and no element.
template <class... Ts> constexpr int left(Ts... ts) { return (... - show!(ts)); }
static_assert(left(1, 2.5, 2.5) == -3);
template <class... Ts> constexpr int none(Ts... ts) { return sum(0, show!(ts)...); }
static_assert(none() == 0);
template <class... Ts> constexpr bool all(Ts... ts) { return ((show!(ts) == 1) && ...); }
static_assert(all() && all(1) && !all(1, 2.5));

// A '<' in a pattern opens a template argument list where the parser's
// rule says so: after a name that names a template (the body's own names
// are known where they are used), else it is a less-than.
template <class T> constexpr int vt = 3;
namespace ns {
template <class T> constexpr int w = 4;
constexpr int x = 0;
}
struct H {
  template <int N> constexpr int get() const { return N; }
  int m = 0;
};
template <class... Ts> constexpr int angles(Ts... ts) {
  int a = 1;
  H h;
  return sum(0, a < show!(ts)...) * 10000 + sum(vt<int>, show!(ts)...) * 1000 +
         sum(ns::w<int>, show!(ts)...) * 100 + sum(0, ns::x < show!(ts)...) * 10 +
         sum(h.get<5>(), show!(ts)...) - sum(0, h.m < show!(ts)...);
}
static_assert(angles(1, 2.5) == 1 * 10000 + 6 * 1000 + 7 * 100 + 2 * 10 + 8 - 2);
template <class... Ts> constexpr int param(int a, Ts... ts) { return sum(0, a < show!(ts)...); }
static_assert(param(1, 1, 2.5) == 1);
// A body's packs are expanded a statement at a time, as it is read: the
// statements before are known, so the type of an object they declare is
// known however it is declared.
template <class T> struct HB {
  template <int N> constexpr int get() const { return N; }
  int m = 0;
};
template <class... Ts> constexpr int earlier(Ts... ts) {
  auto x = H{};
  decltype(x) d;
  const auto &r = d;
  HB<int> y;
  if (sum(0, x.m < show!(ts)...) != 2)
    return -1;
  for (int i = sum(0, r.m < show!(ts)...); i != 2;)
    return -2;
  return sum(0, d.m < show!(ts)...) * 1000 + sum(y.get<6>(), show!(ts)...) * 100 +
         sum(0, y.m < show!(ts)...) * 10 + sum(x.get<1>(), show!(ts)...);
}
static_assert(earlier(1, 2.5) == 2 * 1000 + 9 * 100 + 2 * 10 + 4);
template <class... Ts> constexpr int loop(Ts... ts) {
  H h;
  int n = 0;
  do
    n += sum(0, h.m < show!(ts)...);
  while (sum(0, h.m < show!(ts)...) * 3 > n);
  return n;
}
static_assert(loop(1, 2.5) == 6);
// So are the bodies of member functions: in a member list read late (it
// uses a macro outside the bodies), and of a class template whose member
// list is read as written.
struct F {
  int f = 0;
  template <int N> constexpr int g() const { return N; }
};
template <class... Ts> struct Late {
  static constexpr int k = show!(1);
  static constexpr int typed(Ts... ts) {
    F x;
    HB<int> y;
    return sum(0, x.f < show!(ts)...) * 100 + sum(0, y.m < show!(ts)...) * 10 +
           sum(x.g<show!(ts)>()...);
  }
  constexpr int member(Ts... ts) const {
    const F &x = F{};
    return sum(0, x.f < show!(ts)...);
  }
  // The class's own pack.
  static constexpr int own() {
    F x;
    return sum(0, x.f < show!(Ts{})...) * 10 + sum(x.g<show!(Ts{})>()...);
  }
};
static_assert(Late<int, double>::own() == 2 * 10 + 3);
static_assert(Late<int, double>::typed(1, 2.5) == 2 * 100 + 2 * 10 + 3);
static_assert(Late<int, double>{}.member(1, 2.5) == 2);
template <class... Ts> struct Written {
  static constexpr int typed(Ts... ts) {
    F x;
    return sum(0, x.f < show!(ts)...) * 10 + sum(x.g<show!(ts)>()...);
  }
  static constexpr int own() {
    F x;
    return sum(0, x.f < show!(Ts{})...) * 10 + sum(x.g<show!(Ts{})>()...);
  }
};
static_assert(Written<int, double>::typed(1, 2.5) == 2 * 10 + 3);
static_assert(Written<int, double>::own() == 2 * 10 + 3);
// And of a nested class's member functions.
template <class... Ts> struct Outer {
  static constexpr int k = show!(1);
  struct Inner {
    static constexpr int own() {
      F x;
      return sum(0, x.f < show!(Ts{})...) * 10 + sum(x.g<show!(Ts{})>()...);
    }
    struct Deeper {
      constexpr int own() const {
        HB<int> y;
        return sum(0, y.m < show!(Ts{})...);
      }
    };
  };
};
static_assert(Outer<int, double>::Inner::own() == 2 * 10 + 3);
static_assert(Outer<int, double>::Inner::Deeper{}.own() == 2);

// The input of a macro call in a copy ends where the copy ends.
consteval int rest_count() {
  int n = 0;
  for (auto in = std::meta::current_input();
       !std::meta::token_at(in).is_empty(); in = std::meta::next_input(in))
    ++n;
  return n;
}
consteval seq rest_impl(seq, seq) { return ^^{ \(std::meta::reflect_constant(rest_count())) }; }
consteval rest!(int) = rest_impl;
consteval rest!(double) = rest_impl;
template <class... Ts> constexpr int rest_list(Ts... ts) { return sum(rest!(ts) * 10 + 1 ...); }
static_assert(rest_list(1, 2.5, 1) == 3 * 41);
template <class... Ts> constexpr int rest_fold(Ts... ts) { return (rest!(ts) * 10 + ...); }
static_assert(rest_fold(1, 2.5) == 40);

// A receiver macro in a copy: its receiver is that copy's element
// (each copy after the first has locations of its own), in a body, a member
// list and a variable template's initializer.
struct RV { int v; };
consteval seq twov(seq r, seq) { return ^^{ ((\(r)).v * 10 + (\(r)).v) }; }
consteval twov!(this auto&&, ...) = twov;
template <class... Ts> constexpr int rfold(Ts... ts) { return ((ts).twov!() + ...); }
static_assert(rfold(RV{1}, RV{2}, RV{3}) == 66);
template <class... Ts> constexpr int rlist(Ts... ts) { return sum(ts.twov!()...); }
static_assert(rlist(RV{1}, RV{2}) == 33);
template <int... Ns> struct RL {
  static constexpr int v = (RV{Ns}.twov!() + ...);
};
static_assert(RL<1, 4>::v == 55);
template <int... Ns> constexpr int rvar = sum(RV{Ns}.twov!()...);
static_assert(rvar<2, 3> == 55);

// '^^' reflects the type a macro call expands to.
static_assert(^^typ!(1L) == ^^long long);
