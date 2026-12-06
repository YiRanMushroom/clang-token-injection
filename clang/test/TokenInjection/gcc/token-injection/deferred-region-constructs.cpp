// Converted from gcc/testsuite/g++.dg/token-injection/deferred-region-constructs.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Constructs in the part of a block that waits for the instantiation (the
// code after a dependent macro call), parsed there as template code:
// structured bindings, lambdas capturing variables of the region, labels,
// local typedefs and local classes (combination test round 2).
#include <meta>
using seq = std::meta::token_sequence;
consteval seq same(seq r, seq) { return ^^{ (\(r)) }; } consteval same!(this auto&&, ...) = same;
consteval seq getv(seq r, seq) { return ^^{ (\(r)).v }; } consteval getv!(this auto&&, ...) = getv;
struct A { int v = 1; };
struct P2 { int a, b; };

template <class T> constexpr int sb(T t) {
  auto u = t.same!();
  auto [x, y] = P2{u.v, u.v + 1};
  return x + y;
}
template <class T> constexpr int ref_all(T t) {
  auto u = t.same!();
  auto l = [&] { return u.v; };
  return l();
}
template <class T> constexpr int copy_all(T t) {
  auto u = t.same!();
  auto l = [=] { return u.v + 1; };
  return l();
}
template <class T> constexpr int generic(T t) {
  auto u = t.same!();
  auto l = [&](auto k) { return u.v + k; };
  return l(2);
}
template <class T> constexpr int ret_type(T t) {
  auto u = t.same!();
  auto l = [&]() -> int { return u.v; };
  return l();
}
template <class T> constexpr int ref_var(T t) {
  auto u = t.same!();
  auto& ref = u;
  auto l = [&] { return ref.v; };
  return l();
}
template <class T> constexpr int explicit_cap(T t) {
  auto u = t.same!();
  auto l = [u] { return u.v; };
  return l();
}
template <class T> int label(T t) {
  int n = t.getv!();
again:
  if (n++ < 5) goto again;
  return n;
}
template <class T> int alias(T t) {
  auto u = t.same!();
  using U = decltype(u);
  U x{};
  return x.v;
}
template <class T> int local_class(T t) {
  auto u = t.same!();
  struct Local { static int f(const T& q) { return q.v + 10; } };
  return Local::f(u);
}

static_assert(sb(A{}) == 3);
static_assert(ref_all(A{}) == 1);
static_assert(copy_all(A{}) == 2);
static_assert(generic(A{}) == 3);
static_assert(ret_type(A{}) == 1);
static_assert(ref_var(A{}) == 1);
static_assert(explicit_cap(A{}) == 1);

int main() {
  if (sb(A{}) != 3 || ref_all(A{}) != 1 || copy_all(A{}) != 2)
    __builtin_abort ();
  if (label(A{}) != 6 || alias(A{}) != 1 || local_class(A{}) != 11)
    __builtin_abort ();
}
